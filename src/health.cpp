// Real internet check + self-repair ladder + owner alerts + online/offline sounds.
#include <HTTPClient.h>
#include <NetworkClient.h>

#include "app.h"

static volatile bool ok = false, wasEverOnline = false;
static volatile uint32_t badSince = 0;  // millis when internet was first seen missing (0 = fine)
static RTC_NOINIT_ATTR uint32_t healthReboots;  // consecutive reboots done by the ladder (survives reset)

bool internetOk() { return ok; }
bool everOnline() { return wasEverOnline; }
uint32_t offlineSeconds() { return badSince ? (millis() - badSince) / 1000 : 0; }

const char *uplinkName() {
  if (!ok) return "";
  if (ethUplinkReady()) return "ethernet";
  return "cellular";
}

Overall overall() {
  if (otaBusy) return OV_UPDATING;
  if (ok) return OV_ONLINE;
  CellState s = cellInfo().state;
  if ((s == CELL_NO_SIM || s == CELL_DENIED) && !ethUplinkReady()) return OV_NEEDS_HUMAN;
  return wasEverOnline ? OV_OFFLINE : OV_CONNECTING;
}

static bool probe() {
  if (!cellHasIp() && !ethUplinkReady()) return false;
  {
    HTTPClient http;
    http.setTimeout(8000);
    http.setConnectTimeout(8000);
    if (http.begin("http://connectivitycheck.gstatic.com/generate_204")) {
      int code = http.GET();
      http.end();
      if (code == 204) return true;
    }
  }
  NetworkClient c;  // fallback: plain TCP to a well-known anycast address (no DNS involved)
  bool tcp = c.connect(IPAddress(1, 1, 1, 1), 443, 6000);
  c.stop();
  return tcp;
}

static void healthTask(void *) {
  if (esp_reset_reason() == ESP_RST_POWERON) healthReboots = 0;
  uint32_t bootAt = millis();
  int step = 0;
  bool alerted = false;
  int fails = 0;
  for (;;) {
    bool good = probe();
    if (good) {
      fails = 0;
      if (!ok) {
        uint32_t downMin = offlineSeconds() / 60;
        ok = true;
        logf("health: internet OK via %s", uplinkName());
        play(SND_ONLINE);
        if (alerted) smsQueue(cfg.ownerPhone, "Box is back online after " + String(downMin) + " min.");
        if (!wasEverOnline) configTzTime(TZ_ISRAEL, "pool.ntp.org", "time.google.com");
        wasEverOnline = true;
        otaMarkHealthy();
      }
      badSince = 0;
      step = 0;
      alerted = false;
      healthReboots = 0;
    } else {
      fails++;
      if (!badSince) badSince = millis();
      // two failed checks in a row before we call it "offline" (avoids flapping on one lost packet)
      if (ok && fails >= 2) {
        ok = false;
        logf("health: internet LOST");
        play(SND_OFFLINE);
        if (ethUplinkReady()) ethMarkBad(10 * 60000);  // fall back to cellular for 10 minutes
      }
      uint32_t bad = (millis() - badSince) / 1000;
      bool booting = millis() - bootAt < 180000;  // give the first connection 3 minutes
      CellState cs = cellInfo().state;
      // only step in once the modem is registered; while it searches, cell.cpp handles it (10 min, then power cycle)
      bool fixable = (cs == CELL_CONNECTING || cs == CELL_ONLINE || cs == CELL_ERROR) && !otaBusy;
      static uint32_t ladderSince = 0;  // how long it has been broken while the modem was registered
      if (!fixable) ladderSince = 0;  // keep the step: escalation continues after re-registering
      else if (!ladderSince) ladderSince = millis();
      uint32_t ladder = ladderSince ? (millis() - ladderSince) / 1000 : 0;
      if (!booting && fixable) {
        if (step < 1 && ladder > 120) { step = 1; logf("health: offline 2 min -> reconnect"); cellRequestReconnect(); }
        else if (step < 2 && ladder > 300) { step = 2; logf("health: offline 5 min -> modem power cycle"); cellRequestPowerCycle(); }
        else if (step < 3 && ladder > 900) {
          step = 3;
          if (healthReboots < 3) {
            healthReboots++;
            logf("health: offline 15 min -> reboot (%u)", healthReboots);
            delay(500);
            ESP.restart();
          }
          logf("health: offline 15 min, reboot limit reached; power-cycling modem every 30 min");
        } else if (step >= 3 && ladder > 900 + 1800 * (step - 2)) {
          step++;
          cellRequestPowerCycle();
        }
      }
      if (!alerted && bad > 1800 && cfg.ownerPhone.length()) {
        alerted = true;
        CellInfo c = cellInfo();
        smsQueue(cfg.ownerPhone, String("Box offline 30 min. Cell: ") + cellStateName(c.state) + ", signal " + c.csq + "/31.");
      }
    }
    vTaskDelay(pdMS_TO_TICKS(ok ? 60000 : 20000));
  }
}

void healthStart() { xTaskCreatePinnedToCore(healthTask, "health", 8192, nullptr, 1, nullptr, 1); }
