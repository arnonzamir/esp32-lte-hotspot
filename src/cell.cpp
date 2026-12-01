// A7670C: power management, PPP data session (CMUX), status, network time, SMS commands/alerts.
#include <PPP.h>
#include <sys/time.h>

#include <vector>

#include "app.h"
#include "board.h"

static CellInfo info = {CELL_OFF, 99, "", "", "", "", "", "", 0};
static SemaphoreHandle_t muxH = nullptr;
static SemaphoreHandle_t lockMux() {
  if (!muxH) muxH = xSemaphoreCreateMutex();
  return muxH;
}
#define mux lockMux()
static volatile bool reconnectReq = false, powerCycleReq = false;

struct Sms { String to, text; };
static std::vector<Sms> outbox;

static const char *stateNames[] = {"Off", "Starting modem", "No SIM card", "Searching for network",
                                   "Network refused the SIM", "Connecting", "Online", "Modem not responding"};
const char *cellStateName(CellState s) { return stateNames[s]; }

int signalBars(int csq) {
  if (csq == 99 || csq <= 0) return 0;
  return csq >= 20 ? 5 : csq >= 15 ? 4 : csq >= 10 ? 3 : csq >= 5 ? 2 : 1;
}

CellInfo cellInfo() {
  xSemaphoreTake(mux, portMAX_DELAY);
  CellInfo c = info;
  xSemaphoreGive(mux);
  return c;
}

static void setState(CellState s) {
  if (info.state != s) logf("cell: %s", stateNames[s]);
  info.state = s;
}
static void setField(char *dst, size_t n, const String &v) {
  xSemaphoreTake(mux, portMAX_DELAY);
  strlcpy(dst, v.c_str(), n);
  xSemaphoreGive(mux);
}

void cellRequestReconnect() { reconnectReq = true; }
void cellRequestPowerCycle() { powerCycleReq = true; }
bool cellHasIp() { return info.state == CELL_ONLINE && PPP.hasIP(); }

void smsQueue(const String &to, const String &text) {
  if (!to.length()) return;
  xSemaphoreTake(mux, portMAX_DELAY);
  outbox.push_back({to, text});
  xSemaphoreGive(mux);
}

static String digitsOnly(const String &s) {
  String d;
  for (char c : s) if (isDigit(c)) d += c;
  return d;
}
bool phoneMatchesOwner(const String &num) {
  String a = digitsOnly(num), b = digitsOnly(cfg.ownerPhone);
  if (a.length() < 9 || b.length() < 9) return false;
  return a.substring(a.length() - 9) == b.substring(b.length() - 9);
}

// ---------- raw UART access (modem not owned by PPP) ----------
static String rawAt(const char *cmd, uint32_t ms) {
  while (Serial1.available()) Serial1.read();
  Serial1.printf("%s\r\n", cmd);
  String r;
  uint32_t t0 = millis();
  while (millis() - t0 < ms) {
    while (Serial1.available()) r += (char)Serial1.read();
    if (r.indexOf("OK\r\n") >= 0 || r.indexOf("ERROR") >= 0) break;
    delay(5);
  }
  return r;
}
static bool answers() {
  for (int i = 0; i < 3; i++)
    if (rawAt("AT", 300).indexOf("OK") >= 0) return true;
  return false;
}
static bool waitAnswer(uint32_t ms) {
  uint32_t t0 = millis();
  while (millis() - t0 < ms) {
    if (answers()) return true;
    delay(500);
  }
  return false;
}
static void pwrkey(uint32_t ms) {
  digitalWrite(CELL_PWRKEY, HIGH);
  delay(ms);
  digitalWrite(CELL_PWRKEY, LOW);
}

static bool modemPowerUp(bool forceCycle) {
  Serial1.begin(115200, SERIAL_8N1, CELL_RX, CELL_TX);
  bool ok = false;
  if (!forceCycle) {
    ok = answers();
    if (!ok) {  // maybe still in CMUX from a previous session: send CMUX close-down, then try again
      const uint8_t cld[] = {0xF9, 0x03, 0xEF, 0x05, 0xC3, 0x01, 0xF2, 0xF9};
      Serial1.write(cld, sizeof cld);
      delay(1500);
      ok = answers();
    }
    if (!ok) {
      logf("cell: modem silent, pressing power key");
      pwrkey(1000);
      ok = waitAnswer(15000);
    }
  }
  if (!ok) {
    logf("cell: power-cycling modem");
    pwrkey(3500);  // long press = power off
    delay(6000);
    pwrkey(1000);  // short press = power on
    ok = waitAnswer(25000);
  }
  if (ok) {
    rawAt("ATE0", 500);
    rawAt("AT+CTZU=1", 500);   // take time zone/time from the network
    rawAt("AT+CNMP=38", 1000); // LTE only: Israel has no 2G, and scanning it slows registration
    rawAt("AT+CMGF=1", 500);   // SMS text mode
    rawAt("AT+CSCS=\"GSM\"", 500);
    String r = rawAt("AT+CGSN", 1000);
    String imei;
    for (char c : r) if (isDigit(c)) imei += c;
    setField(info.imei, sizeof info.imei, imei.substring(0, 15));
  }
  Serial1.end();
  return ok;
}

// ---------- helpers on the PPP command channel ----------
static String field(const String &r, const char *tag) {  // text after "<tag>" up to end of line
  int i = r.indexOf(tag);
  if (i < 0) return "";
  String v = r.substring(i + strlen(tag));
  int e = v.indexOf('\r');
  if (e < 0) e = v.indexOf('\n');
  if (e >= 0) v = v.substring(0, e);
  v.trim();
  return v;
}

static int regState() {
  String r;
  PPP.cmd("AT+CEREG?", r, 1000);
  String v = field(r, "+CEREG:");
  int c = v.indexOf(',');
  return c < 0 ? -1 : v.substring(c + 1).toInt();
}

static void syncClockFromNetwork() {
  if (timeValid()) return;
  String r;
  if (!PPP.cmd("AT+CCLK?", r, 1000)) return;
  String v = field(r, "+CCLK:");  // "26/12/01,14:05:33+08"  (local time, tz in quarter hours)
  v.replace("\"", "");
  if (v.length() < 17) return;
  struct tm t = {};
  t.tm_year = 2000 + v.substring(0, 2).toInt() - 1900;
  t.tm_mon = v.substring(3, 5).toInt() - 1;
  t.tm_mday = v.substring(6, 8).toInt();
  t.tm_hour = v.substring(9, 11).toInt();
  t.tm_min = v.substring(12, 14).toInt();
  t.tm_sec = v.substring(15, 17).toInt();
  int yy = v.substring(0, 2).toInt();
  if (yy < 24 || yy > 60) return;  // modem has no network time yet (it reports 70/01/01)
  // with AT+CTZU=1 the modem clock is local time; interpret it in the Israel time zone
  t.tm_isdst = -1;
  time_t utc = mktime(&t);
  struct timeval tv = {utc, 0};
  settimeofday(&tv, nullptr);
  logf("time set from cellular network");
}

static void refreshInfo() {
  String r;
  if (PPP.cmd("AT+CSQ", r, 1000)) info.csq = field(r, "+CSQ:").toInt();
  if (PPP.cmd("AT+CPSI?", r, 1500)) {
    String t = field(r, "+CPSI:");
    String tech = t.substring(0, t.indexOf(','));
    if (tech == "LTE") tech = "4G";
    else if (tech == "WCDMA") tech = "3G";
    else if (tech == "GSM") tech = "2G";
    else if (tech == "NO SERVICE") tech = "";
    setField(info.tech, sizeof info.tech, tech);
  }
  if (PPP.cmd("AT+COPS?", r, 1500)) {
    int q1 = r.indexOf('"'), q2 = q1 >= 0 ? r.indexOf('"', q1 + 1) : -1;
    if (q2 > q1) setField(info.op, sizeof info.op, r.substring(q1 + 1, q2));
  }
  syncClockFromNetwork();
}

// ---------- SMS ----------
static String statusText() {
  CellInfo c = cellInfo();
  String s = String(internetOk() ? "Online" : "OFFLINE");
  if (internetOk()) s += String(" via ") + uplinkName();
  else s += " for " + String(offlineSeconds() / 60) + " min";
  s += ". Cell: " + String(stateNames[c.state]) + ", " + c.op + " " + c.tech + ", signal " + String(c.csq) + "/31";
  s += ". Wi-Fi devices: " + String(wifiClientCount());
  if (cfg.ethMode == ETH_SHARE) s += ", wired devices: " + String(ethLanClients());
  s += ". Up " + String(millis() / 3600000) + "h" + String((millis() / 60000) % 60) + "m. FW " FW_VERSION;
  return s;
}

static void handleSms(const String &from, String body) {
  body.trim();
  String cmd = body;
  cmd.toUpperCase();
  logf("sms from %s: %s", from.c_str(), body.c_str());
  if (!phoneMatchesOwner(from)) {
    logf("sms ignored (not the owner number)");
    return;
  }
  if (cmd.startsWith("STATUS")) smsQueue(from, statusText());
  else if (cmd.startsWith("FIX")) {
    smsQueue(from, "Reconnecting cellular now.");
    reconnectReq = true;
  } else if (cmd.startsWith("MODEM")) {
    smsQueue(from, "Power-cycling the modem now.");
    powerCycleReq = true;
  } else if (cmd.startsWith("REBOOT")) {
    smsQueue(from, "Rebooting the box now.");
    xTaskCreate([](void *) { vTaskDelay(pdMS_TO_TICKS(15000)); ESP.restart(); }, "rb", 2048, nullptr, 1, nullptr);
  } else if (cmd.startsWith("UPDATE")) {
    smsQueue(from, "Checking for a firmware update. Current: " FW_VERSION);
    otaRequestCheck();
  } else {
    smsQueue(from, "Commands: STATUS, FIX, MODEM, REBOOT, UPDATE");
  }
}

static void pollSms() {
  String r;
  if (!PPP.cmd("AT+CMGL=\"REC UNREAD\"", r, 5000)) return;
  int pos = 0;
  bool any = false;
  while ((pos = r.indexOf("+CMGL:", pos)) >= 0) {
    int eol = r.indexOf('\n', pos);
    if (eol < 0) break;
    String hdr = r.substring(pos, eol);
    // +CMGL: 3,"REC UNREAD","+972501234567","","26/12/01,14:05:33+08"
    int q = 0, from1 = -1, from2 = -1;
    for (int i = 0; i < (int)hdr.length(); i++)
      if (hdr[i] == '"') {
        q++;
        if (q == 3) from1 = i + 1;
        if (q == 4) { from2 = i; break; }
      }
    int next = r.indexOf("+CMGL:", eol);
    String body = r.substring(eol + 1, next < 0 ? r.lastIndexOf("OK") : next);
    if (from1 > 0 && from2 > from1) handleSms(hdr.substring(from1, from2), body);
    any = true;
    pos = eol;
  }
  if (any) PPP.cmd("AT+CMGD=0,1", r, 5000);  // delete all read messages
}

static void flushOutbox() {
  for (;;) {
    xSemaphoreTake(mux, portMAX_DELAY);
    if (outbox.empty()) { xSemaphoreGive(mux); return; }
    Sms m = outbox.front();
    outbox.erase(outbox.begin());
    xSemaphoreGive(mux);
    bool ok = PPP.sms(m.to, m.text);
    logf("sms to %s %s", m.to.c_str(), ok ? "sent" : "FAILED");
  }
}

// ---------- main task ----------
static bool waitFor(uint32_t ms) {  // sleep, but wake early on a request; returns true if interrupted
  uint32_t t0 = millis();
  while (millis() - t0 < ms) {
    if (reconnectReq || powerCycleReq) return true;
    vTaskDelay(pdMS_TO_TICKS(250));
  }
  return false;
}

static void cellTask(void *) {
  bool forceCycle = false;
  for (;;) {
    reconnectReq = false;
    if (powerCycleReq) forceCycle = true;
    powerCycleReq = false;
    setState(CELL_STARTING);
    info.upSince = 0;
    info.csq = 99;
    setField(info.tech, sizeof info.tech, "");
    setField(info.ip, sizeof info.ip, "");

    if (!modemPowerUp(forceCycle)) {
      setState(CELL_ERROR);
      forceCycle = true;
      waitFor(30000);
      continue;
    }
    forceCycle = false;

    PPP.setApn(cfg.apn.c_str());
    PPP.setPins(CELL_TX, CELL_RX);
    if (!PPP.begin(PPP_MODEM_GENERIC, 1, 115200)) {
      logf("cell: PPP start failed");
      setState(CELL_ERROR);
      forceCycle = true;
      waitFor(10000);
      continue;
    }

    String r;
    PPP.cmd("AT+COPS=3,0", r, 1000);  // long operator names
    bool simOk = false;
    for (int i = 0; i < 10 && !simOk; i++) {
      simOk = PPP.cmd("AT+CPIN?", r, 2000) && r.indexOf("READY") >= 0;
      if (!simOk) vTaskDelay(pdMS_TO_TICKS(1500));
    }
    if (!simOk) {
      setState(CELL_NO_SIM);
      PPP.end();
      waitFor(60000);
      continue;
    }
    if (PPP.cmd("AT+CICCID", r, 1000)) setField(info.iccid, sizeof info.iccid, field(r, "+ICCID:"));
    if (PPP.cmd("AT+CNUM", r, 1000)) {
      int q1 = r.indexOf("\",\""), q2 = q1 >= 0 ? r.indexOf('"', q1 + 3) : -1;
      if (q2 > q1) setField(info.phone, sizeof info.phone, r.substring(q1 + 3, q2));
    }

    // registration
    setState(CELL_SEARCHING);
    uint32_t t0 = millis(), lastSms = 0;
    bool registered = false;
    while (!reconnectReq && !powerCycleReq && millis() - t0 < 600000) {  // registration can take minutes; don't interrupt it
      refreshInfo();
      int reg = regState();
      if (reg == 1 || reg == 5) { registered = true; break; }
      setState(reg == 3 ? CELL_DENIED : CELL_SEARCHING);
      if ((millis() - t0) % 30000 < 3500) logf("cell: searching... reg=%d signal=%d/31 %s", reg, info.csq, info.tech);
      if (millis() - lastSms > 20000) { pollSms(); flushOutbox(); lastSms = millis(); }
      vTaskDelay(pdMS_TO_TICKS(3000));
    }
    if (!registered) {
      PPP.end();
      if (!reconnectReq) forceCycle = true;  // registration timeout: start from a clean modem
      continue;
    }
    refreshInfo();
    logf("cell: registered on %s %s, signal %d/31", info.op, info.tech, info.csq);
    pollSms();
    flushOutbox();

    // data session; CMUX keeps a command channel for status and SMS
    setState(CELL_CONNECTING);
    PPP.mode(ESP_MODEM_MODE_CMUX);
    if (!PPP.waitStatusBits(ESP_NETIF_CONNECTED_BIT, 30000)) {
      logf("cell: data session failed (APN?)");
      PPP.end();
      setState(CELL_ERROR);
      forceCycle = true;
      waitFor(5000);
      continue;
    }
    setField(info.ip, sizeof info.ip, PPP.localIP().toString());
    info.upSince = millis();
    setState(CELL_ONLINE);
    logf("cell: online, IP %s", info.ip);
    pickDefaultRoute();

    uint32_t lastInfo = 0, downSince = 0;
    lastSms = 0;
    while (!reconnectReq && !powerCycleReq) {
      if (millis() - lastInfo > 15000) { refreshInfo(); lastInfo = millis(); }
      if (millis() - lastSms > 20000) { pollSms(); lastSms = millis(); }
      flushOutbox();
      if (PPP.connected()) downSince = 0;
      else if (!downSince) downSince = millis();
      else if (millis() - downSince > 60000) { logf("cell: PPP dropped"); break; }
      waitFor(2000);
    }
    logf("cell: restarting (%s)", powerCycleReq ? "modem power cycle" : reconnectReq ? "reconnect requested" : "link lost");
    setState(CELL_STARTING);
    info.upSince = 0;
    PPP.end();
    pickDefaultRoute();
    forceCycle = powerCycleReq;
    vTaskDelay(pdMS_TO_TICKS(1000));
  }
}

void cellStart() {
  xTaskCreatePinnedToCore(cellTask, "cell", 10240, nullptr, 2, nullptr, 1);
}
