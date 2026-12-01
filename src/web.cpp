// Web: the simple page for the user, the PIN-protected technician page, captive-portal handling,
// firmware upload and the printable sticker.
#include <Update.h>
#include <WebServer.h>
#include <WiFi.h>
#include <esp_wifi.h>
#include <qrcode.h>

#include "app.h"
#include "web_admin.h"
#include "web_user.h"

static WebServer server(80);
volatile uint32_t fixingUntil = 0;

int wifiClientCount() {
  wifi_sta_list_t l;
  return esp_wifi_ap_get_sta_list(&l) == ESP_OK ? l.num : 0;
}

static String esc(const String &s) {
  String o;
  for (char c : s) {
    if (c == '"' || c == '\\') o += '\\';
    if (c == '\n') o += "\\n";
    else if ((uint8_t)c >= 0x20) o += c;
  }
  return o;
}
static String htmlEsc(const String &s) {
  String o;
  for (char c : s) {
    if (c == '<') o += "&lt;";
    else if (c == '>') o += "&gt;";
    else if (c == '&') o += "&amp;";
    else if (c == '"') o += "&quot;";
    else o += c;
  }
  return o;
}

static bool fromInside() {
  IPAddress l = server.client().localIP();
  return l == IPAddress(192, 168, 4, 1) || l == IPAddress(192, 168, 5, 1);
}
static String selfBase() {
  return server.client().localIP() == IPAddress(192, 168, 5, 1) ? "http://" LAN_IP_STR "/" : "http://" AP_IP_STR "/";
}
static bool admin() {
  if (!fromInside()) { server.send(403, "text/plain", "forbidden"); return false; }
  if (!server.authenticate("admin", cfg.adminPin.c_str())) { server.requestAuthentication(BASIC_AUTH, "Hotspot technician"); return false; }
  return true;
}

// ---------------- user API ----------------
static void apiStatus() {
  if (!fromInside()) return server.send(403, "text/plain", "forbidden");
  CellInfo c = cellInfo();
  static const char *ovName[] = {"connecting", "online", "offline", "human", "updating"};
  Overall o = overall();
  int fixLeft = (int32_t)(fixingUntil - millis()) > 0 ? (fixingUntil - millis()) / 1000 : 0;
  if (o == OV_ONLINE) fixLeft = 0;
  String j = "{";
  j += "\"ov\":\"" + String(ovName[o]) + "\"";
  j += ",\"human\":\"" + String(c.state == CELL_DENIED ? "denied" : "sim") + "\"";
  j += ",\"via\":\"" + String(uplinkName()) + "\"";
  j += ",\"bars\":" + String(signalBars(c.csq));
  j += ",\"op\":\"" + esc(c.op) + "\",\"tech\":\"" + esc(c.tech) + "\"";
  j += ",\"devices\":" + String(wifiClientCount() + ethLanClients());
  j += ",\"offlineMin\":" + String(offlineSeconds() / 60);
  j += ",\"fixing\":" + String(fixLeft);
  j += ",\"lang\":\"" + esc(cfg.lang) + "\"";
  j += ",\"ssid\":\"" + esc(cfg.ssid) + "\"";
  j += ",\"helper\":\"" + esc(cfg.helperName) + "\",\"helperPhone\":\"" + esc(cfg.ownerPhone) + "\"";
  j += "}";
  server.send(200, "application/json", j);
}

static void apiFix() {
  if (!fromInside()) return server.send(403, "text/plain", "forbidden");
  play(SND_CLICK, true);
  cellRequestReconnect();
  if (ethUplinkReady()) ethMarkBad(0);
  fixingUntil = millis() + 90000;
  logf("user pressed 'fix my internet'");
  server.send(200, "text/plain", "ok");
}

static void apiReboot() {
  if (!fromInside()) return server.send(403, "text/plain", "forbidden");
  play(SND_CLICK, true);
  logf("user pressed 'restart the box'");
  server.send(200, "text/plain", "ok");
  delay(800);
  ESP.restart();
}

// ---------------- technician API ----------------
static void adminStatus() {
  if (!admin()) return;
  CellInfo c = cellInfo();
  String j = "{";
  j += "\"fw\":\"" FW_VERSION "\",\"uptime\":" + String(millis() / 1000);
  j += ",\"internet\":" + String(internetOk() ? "true" : "false") + ",\"via\":\"" + uplinkName() + "\"";
  j += ",\"offlineSec\":" + String(offlineSeconds()) + ",\"captive\":" + String(captiveMode() ? "true" : "false");
  j += ",\"cell\":{\"state\":\"" + String(cellStateName(c.state)) + "\",\"csq\":" + String(c.csq) + ",\"op\":\"" + esc(c.op) +
       "\",\"tech\":\"" + esc(c.tech) + "\",\"ip\":\"" + c.ip + "\",\"imei\":\"" + c.imei + "\",\"iccid\":\"" + c.iccid +
       "\",\"phone\":\"" + esc(c.phone) + "\",\"upSec\":" + String(c.upSince ? (millis() - c.upSince) / 1000 : 0) + "}";
  j += ",\"eth\":{\"mode\":" + String(cfg.ethMode) + ",\"link\":" + String(ethLinkUp() ? "true" : "false") + ",\"ip\":\"" + ethIpStr() +
       "\",\"lanClients\":" + String(ethLanClients()) + "}";
  j += ",\"wifiClients\":" + String(wifiClientCount());
  j += ",\"heap\":" + String(ESP.getFreeHeap());
  j += ",\"ota\":\"" + esc(otaLastResult()) + "\"";
  j += ",\"time\":\"";
  if (timeValid()) {
    time_t now = time(nullptr);
    struct tm t;
    localtime_r(&now, &t);
    char b[24];
    strftime(b, sizeof b, "%Y-%m-%d %H:%M", &t);
    j += b;
  }
  j += "\"";
  j += ",\"settings\":{\"ssid\":\"" + esc(cfg.ssid) + "\",\"apn\":\"" + esc(cfg.apn) + "\",\"ethMode\":" + String(cfg.ethMode) +
       ",\"owner\":\"" + esc(cfg.ownerPhone) + "\",\"helper\":\"" + esc(cfg.helperName) + "\",\"otaUrl\":\"" + esc(cfg.otaUrl) +
       "\",\"autoUpdate\":" + String(cfg.autoUpdate ? "true" : "false") + ",\"lang\":\"" + cfg.lang +
       "\",\"sound\":" + String(cfg.sound ? "true" : "false") + ",\"volume\":" + String(cfg.volume) +
       ",\"quietFrom\":" + String(cfg.quietFrom) + ",\"quietTo\":" + String(cfg.quietTo) + ",\"led\":" + String(cfg.ledLevel) + "}";
  j += ",\"log\":\"" + esc(logDump()) + "\"";
  j += "}";
  server.send(200, "application/json", j);
}

static void adminSave() {
  if (!admin()) return;
  String ssid = server.arg("ssid"), pass = server.arg("pass"), pin = server.arg("pin");
  ssid.trim();
  if (ssid.length() < 1 || ssid.length() > 32) return server.send(400, "text/plain", "Wi-Fi name must be 1-32 characters.");
  if (pass.length() && (pass.length() < 8 || pass.length() > 63)) return server.send(400, "text/plain", "Wi-Fi password must be 8-63 characters.");
  if (pin.length() && pin.length() < 4) return server.send(400, "text/plain", "PIN must be at least 4 characters.");

  uint8_t ethMode = constrain(server.arg("ethMode").toInt(), 0, 2);
  bool needRestart = ssid != cfg.ssid || (pass.length() && pass != cfg.pass) || ethMode != cfg.ethMode;
  bool apnChanged = server.arg("apn") != cfg.apn;

  cfg.ssid = ssid;
  if (pass.length()) cfg.pass = pass;
  if (pin.length()) cfg.adminPin = pin;
  cfg.apn = server.arg("apn");
  cfg.apn.trim();
  cfg.ethMode = ethMode;
  cfg.ownerPhone = server.arg("owner");
  cfg.ownerPhone.trim();
  cfg.helperName = server.arg("helper");
  cfg.helperName.trim();
  cfg.otaUrl = server.arg("otaUrl");
  cfg.otaUrl.trim();
  cfg.autoUpdate = server.arg("autoUpdate") == "1";
  cfg.lang = server.arg("lang") == "en" ? "en" : "he";
  cfg.sound = server.arg("sound") == "1";
  cfg.volume = constrain(server.arg("volume").toInt(), 1, 3);
  cfg.quietFrom = constrain(server.arg("quietFrom").toInt(), 0, 23);
  cfg.quietTo = constrain(server.arg("quietTo").toInt(), 0, 23);
  cfg.ledLevel = constrain(server.arg("led").toInt(), 1, 3);
  saveSettings();
  logf("settings saved by technician");
  if (needRestart) {
    server.send(200, "text/plain", "Saved. Restarting now - reconnect to the Wi-Fi in about 30 seconds.");
    delay(800);
    ESP.restart();
  }
  if (apnChanged) cellRequestReconnect();
  server.send(200, "text/plain", apnChanged ? "Saved. Reconnecting cellular with the new APN." : "Saved.");
}

static void adminAction() {
  if (!admin()) return;
  String a = server.arg("do");
  if (a == "ota") { otaRequestCheck(); return server.send(200, "text/plain", "Checking for updates - see 'Last update check' in a few seconds."); }
  if (a == "sound") { play(SND_TEST, true); return server.send(200, "text/plain", "Playing the online + offline sounds."); }
  if (a == "sms") {
    if (!cfg.ownerPhone.length()) return server.send(400, "text/plain", "Set the owner phone first.");
    smsQueue(cfg.ownerPhone, "Test message from the hotspot box. Reply STATUS for a report.");
    return server.send(200, "text/plain", "Test SMS queued.");
  }
  if (a == "reconnect") { cellRequestReconnect(); return server.send(200, "text/plain", "Reconnecting cellular."); }
  if (a == "modem") { cellRequestPowerCycle(); return server.send(200, "text/plain", "Power-cycling the modem (about a minute)."); }
  if (a == "reboot") { server.send(200, "text/plain", "Rebooting."); delay(800); ESP.restart(); }
  server.send(400, "text/plain", "unknown action");
}

// ---------------- firmware upload ----------------
static bool uploadAuthorized = false;
static void uploadChunk() {
  HTTPUpload &up = server.upload();
  if (up.status == UPLOAD_FILE_START) {
    uploadAuthorized = fromInside() && server.authenticate("admin", cfg.adminPin.c_str());
    if (!uploadAuthorized) return;
    logf("ota: upload started (%s)", up.filename.c_str());
    otaBusy = true;
    if (!Update.begin(UPDATE_SIZE_UNKNOWN)) logf("ota: %s", Update.errorString());
  } else if (up.status == UPLOAD_FILE_WRITE && uploadAuthorized) {
    if (Update.write(up.buf, up.currentSize) != up.currentSize) logf("ota: write error %s", Update.errorString());
  } else if (up.status == UPLOAD_FILE_END && uploadAuthorized) {
    if (Update.end(true)) logf("ota: upload complete, %u bytes", (unsigned)up.totalSize);
    else logf("ota: %s", Update.errorString());
  } else if (up.status == UPLOAD_FILE_ABORTED) {
    Update.abort();
    otaBusy = false;
  }
}
static void uploadDone() {
  if (!uploadAuthorized) { server.requestAuthentication(BASIC_AUTH, "Hotspot technician"); return; }
  if (Update.hasError() || !Update.isFinished()) {
    otaBusy = false;
    server.send(500, "text/plain", String("Update failed: ") + Update.errorString());
    return;
  }
  server.send(200, "text/plain", "Firmware installed. Restarting - it will confirm itself once online, or roll back after 10 minutes.");
  delay(1000);
  ESP.restart();
}

// ---------------- sticker (printable) ----------------
static String *qrOut;
static void qrToSvg(esp_qrcode_handle_t q) {
  int n = esp_qrcode_get_size(q);
  String &s = *qrOut;
  s = "<svg xmlns='http://www.w3.org/2000/svg' viewBox='-4 -4 " + String(n + 8) + " " + String(n + 8) +
      "' shape-rendering='crispEdges'><rect x='-4' y='-4' width='" + String(n + 8) + "' height='" + String(n + 8) +
      "' fill='#fff'/><path fill='#000' d='";
  for (int y = 0; y < n; y++)
    for (int x = 0; x < n; x++)
      if (esp_qrcode_get_module(q, x, y)) s += "M" + String(x) + " " + String(y) + "h1v1h-1z";
  s += "'/></svg>";
}
static String qrSvg(const String &text) {
  String out;
  qrOut = &out;
  esp_qrcode_config_t c = {};
  c.display_func = qrToSvg;
  c.max_qrcode_version = 10;
  c.qrcode_ecc_level = ESP_QRCODE_ECC_MED;
  esp_qrcode_generate(&c, text.c_str());
  return out;
}
static String wifiQrEsc(const String &s) {
  String o;
  for (char c : s) {
    if (c == '\\' || c == ';' || c == ',' || c == ':' || c == '"') o += '\\';
    o += c;
  }
  return o;
}
static void sticker() {
  if (!admin()) return;
  bool he = cfg.lang == "he";
  String wifiQr = qrSvg("WIFI:T:WPA;S:" + wifiQrEsc(cfg.ssid) + ";P:" + wifiQrEsc(cfg.pass) + ";;");
  String pageQr = qrSvg("http://" AP_IP_STR "/");
  String h = "<!doctype html><html lang='" + cfg.lang + "' dir='" + (he ? "rtl" : "ltr") +
             "'><head><meta charset='utf-8'><title>Sticker</title><style>"
             "body{font-family:system-ui,Arial,sans-serif;margin:0;padding:24px;color:#000;background:#fff}"
             ".s{border:3px solid #000;border-radius:18px;padding:22px;max-width:640px}"
             "h1{font-size:34px;margin:0 0 14px}.row{display:flex;gap:22px;align-items:center;margin:16px 0}"
             ".row svg{width:180px;height:180px;flex:none}.t{font-size:22px}.big{font-size:32px;font-weight:700;letter-spacing:.04em}"
             ".n{display:inline-block;width:40px;height:40px;border-radius:50%;background:#000;color:#fff;text-align:center;line-height:40px;font-weight:700;font-size:24px}"
             "@media print{.np{display:none}body{padding:0}}</style></head><body>"
             "<p class='np'><button onclick='print()' style='font-size:18px;padding:8px 16px'>Print</button></p><div class='s'>";
  h += he ? "<h1>האינטרנט האלחוטי</h1>" : "<h1>Wi-Fi Internet</h1>";
  h += "<div class='row'>" + wifiQr + "<div class='t'><span class='n'>1</span> ";
  h += he ? "כדי להתחבר: פתחו את המצלמה בטלפון וכוונו לריבוע." : "To connect: open your phone camera and point it at the square.";
  h += "<br><br>" + String(he ? "שם הרשת:" : "Network name:") + "<div class='big'>" + htmlEsc(cfg.ssid) + "</div>";
  h += String(he ? "סיסמה:" : "Password:") + "<div class='big'>" + htmlEsc(cfg.pass) + "</div></div></div>";
  h += "<div class='row'>" + pageQr + "<div class='t'><span class='n'>2</span> ";
  h += he ? "כדי לראות אם האינטרנט עובד, או לתקן אותו: סרקו את הריבוע הזה." : "To check or fix the internet: scan this square.";
  h += "<br><br><b>" AP_IP_STR "</b></div></div>";
  if (cfg.helperName.length() && cfg.ownerPhone.length())
    h += "<p class='t'>" + String(he ? "צריך עזרה? " : "Need help? ") + htmlEsc(cfg.helperName) + " - " + htmlEsc(cfg.ownerPhone) + "</p>";
  h += "</div></body></html>";
  server.send(200, "text/html; charset=utf-8", h);
}

// ---------------- captive portal ----------------
static void captiveOrHome() {
  String host = server.hostHeader();
  bool ours = host == AP_IP_STR || host == LAN_IP_STR || host.startsWith("hotspot") || host == "box.lan" || host == "wifi.lan";
  if (!ours || server.uri() != "/") {
    server.sendHeader("Location", selfBase());
    server.sendHeader("Cache-Control", "no-store");
    server.send(302, "text/plain", "");
    return;
  }
}

void webStart() {
  server.on("/", HTTP_GET, [] {
    String host = server.hostHeader();
    if (host.length() && host != AP_IP_STR && host != LAN_IP_STR && !host.startsWith("hotspot") && host != "box.lan" && host != "wifi.lan")
      return captiveOrHome();
    server.sendHeader("Cache-Control", "no-store");
    server.send_P(200, "text/html; charset=utf-8", USER_HTML);
  });
  server.on("/api/status", HTTP_GET, apiStatus);
  server.on("/api/fix", HTTP_POST, apiFix);
  server.on("/api/reboot", HTTP_POST, apiReboot);

  server.on("/admin", HTTP_GET, [] { if (admin()) server.send_P(200, "text/html; charset=utf-8", ADMIN_HTML); });
  server.on("/admin/api/status", HTTP_GET, adminStatus);
  server.on("/admin/api/save", HTTP_POST, adminSave);
  server.on("/admin/api/action", HTTP_POST, adminAction);
  server.on("/admin/update", HTTP_POST, uploadDone, uploadChunk);
  server.on("/admin/sticker", HTTP_GET, sticker);

  server.onNotFound(captiveOrHome);  // phones' connectivity probes land here while offline
  server.begin();
}

void webLoop() { server.handleClient(); }
