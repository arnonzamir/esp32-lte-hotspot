#include <Preferences.h>
#include <esp_mac.h>

#include "app.h"

Settings cfg;
static Preferences prefs;

void loadSettings() {
  uint8_t mac[6];
  esp_read_mac(mac, ESP_MAC_WIFI_SOFTAP);
  char defSsid[24], defPin[8];
  snprintf(defSsid, sizeof defSsid, "Hotspot-%02X%02X", mac[4], mac[5]);
  snprintf(defPin, sizeof defPin, "%04u", ((mac[3] << 16) | (mac[4] << 8) | mac[5]) % 10000);

  prefs.begin("hotspot", false);
  cfg.ssid = prefs.getString("ssid", defSsid);
  cfg.pass = prefs.getString("pass", "hotspot123");
  cfg.apn = prefs.getString("apn", "");
  cfg.ethMode = prefs.getUChar("ethMode", ETH_SHARE);
  cfg.adminPin = prefs.getString("pin", defPin);
  cfg.ownerPhone = prefs.getString("owner", "");
  cfg.helperName = prefs.getString("helper", "");
  cfg.otaUrl = prefs.getString("otaUrl", "https://github.com/arnonzamir/esp32-lte-hotspot/releases/latest/download/manifest.json");
  cfg.autoUpdate = prefs.getBool("autoUpd", true);
  cfg.lang = prefs.getString("lang", "he");
  cfg.sound = prefs.getBool("sound", true);
  cfg.volume = prefs.getUChar("vol", 2);
  cfg.quietFrom = prefs.getUChar("qFrom", 22);
  cfg.quietTo = prefs.getUChar("qTo", 8);
  cfg.ledLevel = prefs.getUChar("led", 2);
  prefs.end();
}

void saveSettings() {
  prefs.begin("hotspot", false);
  prefs.putString("ssid", cfg.ssid);
  prefs.putString("pass", cfg.pass);
  prefs.putString("apn", cfg.apn);
  prefs.putUChar("ethMode", cfg.ethMode);
  prefs.putString("pin", cfg.adminPin);
  prefs.putString("owner", cfg.ownerPhone);
  prefs.putString("helper", cfg.helperName);
  prefs.putString("otaUrl", cfg.otaUrl);
  prefs.putBool("autoUpd", cfg.autoUpdate);
  prefs.putString("lang", cfg.lang);
  prefs.putBool("sound", cfg.sound);
  prefs.putUChar("vol", cfg.volume);
  prefs.putUChar("qFrom", cfg.quietFrom);
  prefs.putUChar("qTo", cfg.quietTo);
  prefs.putUChar("led", cfg.ledLevel);
  prefs.end();
}
