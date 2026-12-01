// W5500 Ethernet driven directly through ESP-IDF so the port can be either an uplink (DHCP client)
// or a shared LAN (DHCP server + NAT), which the Arduino ETH wrapper cannot do.
#include <PPP.h>
#include <driver/gpio.h>
#include <driver/spi_master.h>
#include <esp_eth.h>
#include <esp_eth_mac_w5500.h>
#include <esp_eth_phy_w5500.h>
#include <esp_event.h>
#include <esp_mac.h>
#include <esp_netif.h>
#include <esp_netif_net_stack.h>
#include <lwip/lwip_napt.h>
#include <lwip/tcpip.h>

#include "app.h"
#include "board.h"

static esp_netif_t *ethNetif = nullptr;
static esp_eth_handle_t ethHandle = nullptr;
static volatile bool ethLink = false, gotIp = false;
static volatile uint32_t badUntil = 0;

bool ethLinkUp() { return ethLink; }
bool ethUplinkReady() { return cfg.ethMode == ETH_IN && gotIp && (int32_t)(millis() - badUntil) >= 0; }
void ethMarkBad(uint32_t ms) { badUntil = millis() + ms; pickDefaultRoute(); }

String ethIpStr() {
  if (!ethNetif) return "";
  if (cfg.ethMode == ETH_SHARE) return ethLink ? LAN_IP_STR : "";
  esp_netif_ip_info_t ip;
  if (!gotIp || esp_netif_get_ip_info(ethNetif, &ip) != ESP_OK) return "";
  char buf[16];
  snprintf(buf, sizeof buf, IPSTR, IP2STR(&ip.ip));
  return buf;
}

void pickDefaultRoute() {
  if (ethUplinkReady() && ethNetif) esp_netif_set_default_netif(ethNetif);
  else if (PPP.hasIP()) PPP.setDefault();
}

static void onEthEvent(void *, esp_event_base_t base, int32_t id, void *data) {
  if (base == ETH_EVENT) {
    if (id == ETHERNET_EVENT_CONNECTED) { ethLink = true; logf("eth: cable connected"); }
    if (id == ETHERNET_EVENT_DISCONNECTED) { ethLink = false; gotIp = false; logf("eth: cable disconnected"); pickDefaultRoute(); }
  } else if (base == IP_EVENT && id == IP_EVENT_ETH_GOT_IP) {
    auto *e = (ip_event_got_ip_t *)data;
    if (e->esp_netif != ethNetif) return;
    gotIp = true;
    logf("eth: got IP " IPSTR, IP2STR(&e->ip_info.ip));
    pickDefaultRoute();
  } else if (base == IP_EVENT && id == IP_EVENT_ETH_LOST_IP) {
    gotIp = false;
    pickDefaultRoute();
  }
}

static void enableNaptOnEth(void *) {
  struct netif *n = (struct netif *)esp_netif_get_netif_impl(ethNetif);
  if (n) ip_napt_enable_netif(n, 1);
}

void ethStart() {
  if (cfg.ethMode == ETH_OFF) return;

  gpio_install_isr_service(0);  // may already be installed; that's fine
  spi_bus_config_t bus = {};
  bus.mosi_io_num = ETH_MOSI;
  bus.miso_io_num = ETH_MISO;
  bus.sclk_io_num = ETH_SCK;
  bus.quadwp_io_num = -1;
  bus.quadhd_io_num = -1;
  if (spi_bus_initialize(SPI2_HOST, &bus, SPI_DMA_CH_AUTO) != ESP_OK) { logf("eth: SPI init failed"); return; }

  spi_device_interface_config_t dev = {};
  dev.mode = 0;
  dev.clock_speed_hz = 20 * 1000 * 1000;
  dev.spics_io_num = ETH_CS;
  dev.queue_size = 20;
  eth_w5500_config_t w5500 = ETH_W5500_DEFAULT_CONFIG(SPI2_HOST, &dev);
  w5500.int_gpio_num = ETH_IRQ;

  eth_mac_config_t macCfg = ETH_MAC_DEFAULT_CONFIG();
  eth_phy_config_t phyCfg = ETH_PHY_DEFAULT_CONFIG();
  phyCfg.reset_gpio_num = ETH_RST;
  esp_eth_mac_t *mac = esp_eth_mac_new_w5500(&w5500, &macCfg);
  esp_eth_phy_t *phy = esp_eth_phy_new_w5500(&phyCfg);
  esp_eth_config_t ethCfg = ETH_DEFAULT_CONFIG(mac, phy);
  if (!mac || !phy || esp_eth_driver_install(&ethCfg, &ethHandle) != ESP_OK) { logf("eth: W5500 not found"); return; }
  uint8_t macAddr[6];
  esp_read_mac(macAddr, ESP_MAC_ETH);
  esp_eth_ioctl(ethHandle, ETH_CMD_S_MAC_ADDR, macAddr);

  if (cfg.ethMode == ETH_IN) {
    esp_netif_config_t nc = ESP_NETIF_DEFAULT_ETH();
    ethNetif = esp_netif_new(&nc);
  } else {
    static esp_netif_ip_info_t ip;
    ip.ip.addr = ESP_IP4TOADDR(192, 168, 5, 1);
    ip.gw.addr = ESP_IP4TOADDR(192, 168, 5, 1);
    ip.netmask.addr = ESP_IP4TOADDR(255, 255, 255, 0);
    esp_netif_inherent_config_t base = ESP_NETIF_INHERENT_DEFAULT_ETH();
    base.flags = (esp_netif_flags_t)(ESP_NETIF_DHCP_SERVER | ESP_NETIF_FLAG_AUTOUP);
    base.ip_info = &ip;
    base.if_key = "ETH_LAN";
    base.if_desc = "lan";
    base.route_prio = 5;  // never the default route
    esp_netif_config_t nc = {.base = &base, .driver = nullptr, .stack = ESP_NETIF_NETSTACK_DEFAULT_ETH};
    ethNetif = esp_netif_new(&nc);
  }
  esp_netif_attach(ethNetif, esp_eth_new_netif_glue(ethHandle));

  if (cfg.ethMode == ETH_SHARE) {
    esp_netif_dhcps_stop(ethNetif);
    esp_netif_dns_info_t dns = {};
    dns.ip.type = ESP_IPADDR_TYPE_V4;
    dns.ip.u_addr.ip4.addr = ESP_IP4TOADDR(192, 168, 5, 1);
    esp_netif_set_dns_info(ethNetif, ESP_NETIF_DNS_MAIN, &dns);
    uint8_t offerDns = 0x02;  // OFFER_DNS
    esp_netif_dhcps_option(ethNetif, ESP_NETIF_OP_SET, ESP_NETIF_DOMAIN_NAME_SERVER, &offerDns, sizeof offerDns);
    esp_netif_dhcps_start(ethNetif);
    tcpip_callback(enableNaptOnEth, nullptr);
  }

  esp_event_handler_register(ETH_EVENT, ESP_EVENT_ANY_ID, onEthEvent, nullptr);
  esp_event_handler_register(IP_EVENT, IP_EVENT_ETH_GOT_IP, onEthEvent, nullptr);
  esp_event_handler_register(IP_EVENT, IP_EVENT_ETH_LOST_IP, onEthEvent, nullptr);
  esp_eth_start(ethHandle);
  logf("eth: started in %s mode", cfg.ethMode == ETH_IN ? "internet-in" : "share-out");
}
