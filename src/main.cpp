// LTE Wi-Fi hotspot for the Matrion ESP32 board (ESP32 + A7670C + W5500).
// See README.md for the user experience and maintenance notes.
#include <ESPmDNS.h>
#include <WiFi.h>

#include "app.h"
#include "board.h"

void setup() {
  // safe pin states first: keep power, silence the buzzer/motor/relay, LEDs off, modem untouched
  pinMode(PIN_POWER_HOLD, OUTPUT); digitalWrite(PIN_POWER_HOLD, HIGH);
  for (int p : {PIN_BUZZ, PIN_VIB, PIN_RELAY}) { pinMode(p, OUTPUT); digitalWrite(p, LOW); }
  for (int p : {PIN_LED1, PIN_LED2}) { pinMode(p, OUTPUT); digitalWrite(p, HIGH); }
  pinMode(CELL_NRESET, OUTPUT); digitalWrite(CELL_NRESET, LOW);
  pinMode(CELL_PWRKEY, OUTPUT); digitalWrite(CELL_PWRKEY, LOW);
  pinMode(CELL_DTR, OUTPUT); digitalWrite(CELL_DTR, LOW);

  Serial.begin(115200);
  setenv("TZ", TZ_ISRAEL, 1);
  tzset();
  loadSettings();
  logf("boot: firmware " FW_VERSION ", reset reason %d", (int)esp_reset_reason());
  logf("wifi \"%s\", technician PIN %s, wired port mode %d", cfg.ssid.c_str(), cfg.adminPin.c_str(), cfg.ethMode);

  soundStart();
  ledStart();
  play(SND_HELLO);
  otaStart();

  WiFi.AP.begin();
  WiFi.AP.config(IPAddress(192, 168, 4, 1), IPAddress(192, 168, 4, 1), IPAddress(255, 255, 255, 0),
                 IPAddress(192, 168, 4, 2), IPAddress(192, 168, 4, 1));  // clients use our DNS
  WiFi.AP.create(cfg.ssid.c_str(), cfg.pass.c_str(), 6, 0, 10);
  WiFi.AP.waitStatusBits(ESP_NETIF_STARTED_BIT, 3000);
  WiFi.setTxPower(WIFI_POWER_19_5dBm);
  WiFi.AP.enableNAPT(true);

  ethStart();
  dnsStart();
  MDNS.begin("hotspot");
  MDNS.addService("http", "tcp", 80);
  webStart();
  cellStart();
  healthStart();
  enableLoopWDT();
}

// USB serial console for the technician (settings that must not live in the public source):
//   set ssid MyWifi | set pass secret123 | set owner 0501234567 | set helper Arnon | set apn x | set pin 1234
//   set lang he | set eth 0/1/2 | show | ota | sms | reboot
static void serialConsole() {
  static String line;
  while (Serial.available()) {
    char c = Serial.read();
    if (c != '\n' && c != '\r') { if (line.length() < 200) line += c; continue; }
    line.trim();
    if (!line.length()) continue;
    String cmd = line, key, val;
    line = "";
    int s1 = cmd.indexOf(' ');
    String verb = s1 < 0 ? cmd : cmd.substring(0, s1);
    if (verb == "set" && s1 > 0) {
      String rest = cmd.substring(s1 + 1);
      int s2 = rest.indexOf(' ');
      key = s2 < 0 ? rest : rest.substring(0, s2);
      val = s2 < 0 ? "" : rest.substring(s2 + 1);
      val.trim();
      if (key == "ssid") cfg.ssid = val;
      else if (key == "pass" && val.length() >= 8) cfg.pass = val;
      else if (key == "owner") cfg.ownerPhone = val;
      else if (key == "helper") cfg.helperName = val;
      else if (key == "apn") cfg.apn = val;
      else if (key == "pin" && val.length() >= 4) cfg.adminPin = val;
      else if (key == "lang") cfg.lang = val == "en" ? "en" : "he";
      else if (key == "eth") cfg.ethMode = constrain(val.toInt(), 0, 2);
      else if (key == "ota") cfg.otaUrl = val;
      else { Serial.println("ERR unknown key or bad value"); continue; }
      saveSettings();
      Serial.printf("OK %s saved (reboot to apply Wi-Fi/port changes)\n", key.c_str());
    } else if (verb == "show") {
      Serial.printf("ssid=%s pass=%s owner=%s helper=%s apn=%s pin=%s lang=%s eth=%d ota=%s fw=" FW_VERSION "\n",
                    cfg.ssid.c_str(), cfg.pass.c_str(), cfg.ownerPhone.c_str(), cfg.helperName.c_str(), cfg.apn.c_str(),
                    cfg.adminPin.c_str(), cfg.lang.c_str(), cfg.ethMode, cfg.otaUrl.c_str());
    } else if (verb == "ota") {
      otaRequestCheck();
      Serial.println("OK checking for update");
    } else if (verb == "sms") {
      smsQueue(cfg.ownerPhone, "Test message from the hotspot box. Reply STATUS for a report.");
      Serial.println("OK test sms queued");
    } else if (verb == "reboot") {
      ESP.restart();
    } else {
      Serial.println("ERR commands: set <key> <value>, show, ota, sms, reboot");
    }
  }
}

void loop() {
  webLoop();
  serialConsole();
  delay(2);
}
