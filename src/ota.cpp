// Firmware updates.
//  * Pull: a manifest JSON at cfg.otaUrl  {"version":"1.2.3","url":"https://.../firmware.bin"}
//    checked nightly at 03:xx (or on request: SMS "UPDATE" / technician page).
//  * Push: upload a .bin on the technician page (web.cpp).
//  * Safety: the bootloader keeps the previous firmware. A new firmware must reach the internet
//    within 10 minutes of booting, otherwise it rolls back to the previous one automatically.
#include <HTTPClient.h>
#include <HTTPUpdate.h>
#include <NetworkClientSecure.h>
#include <esp_ota_ops.h>
#include <time.h>

#include "app.h"

volatile bool otaBusy = false;
static volatile bool checkReq = false;
static bool pendingVerify = false;
static String lastResult = "No check yet.";
static SemaphoreHandle_t muxH = nullptr;
static SemaphoreHandle_t lockMux() {
  if (!muxH) muxH = xSemaphoreCreateMutex();
  return muxH;
}
#define mux lockMux()

// Tell the Arduino core not to mark a freshly booted firmware as valid by itself; we decide.
extern "C" bool verifyRollbackLater() { return true; }

String otaLastResult() {
  xSemaphoreTake(mux, portMAX_DELAY);
  String r = lastResult;
  xSemaphoreGive(mux);
  return r;
}
static void setResult(const String &s) {
  xSemaphoreTake(mux, portMAX_DELAY);
  lastResult = s;
  xSemaphoreGive(mux);
  logf("ota: %s", s.c_str());
}

void otaRequestCheck() { checkReq = true; }

void otaMarkHealthy() {
  if (!pendingVerify) return;
  esp_ota_mark_app_valid_cancel_rollback();
  pendingVerify = false;
  logf("ota: firmware " FW_VERSION " confirmed healthy");
}

static long verNum(String v) {  // "1.2.3" -> 1002003
  v.trim();
  if (v.startsWith("v")) v = v.substring(1);
  long parts[3] = {0, 0, 0};
  int p = 0;
  for (int i = 0; i < (int)v.length() && p < 3; i++) {
    if (isDigit(v[i])) parts[p] = parts[p] * 10 + (v[i] - '0');
    else if (v[i] == '.') p++;
    else break;
  }
  return parts[0] * 1000000 + parts[1] * 1000 + parts[2];
}

static String jsonStr(const String &j, const char *key) {
  int k = j.indexOf(String("\"") + key + "\"");
  if (k < 0) return "";
  int c = j.indexOf(':', k);
  int q1 = j.indexOf('"', c + 1), q2 = q1 >= 0 ? j.indexOf('"', q1 + 1) : -1;
  return (q1 >= 0 && q2 > q1) ? j.substring(q1 + 1, q2) : "";
}

static void doCheck() {
  if (!cfg.otaUrl.length()) { setResult("No update address configured."); return; }
  if (!internetOk()) { setResult("Skipped: no internet."); return; }

  NetworkClientSecure tls;
  tls.useBuiltinCACertBundle();
  HTTPClient http;
  http.setFollowRedirects(HTTPC_FORCE_FOLLOW_REDIRECTS);
  http.setTimeout(15000);
  if (!http.begin(tls, cfg.otaUrl)) { setResult("Bad update address."); return; }
  int code = http.GET();
  String body = code == 200 ? http.getString() : "";
  http.end();
  if (code != 200) { setResult("Manifest download failed (HTTP " + String(code) + ")."); return; }

  String ver = jsonStr(body, "version"), url = jsonStr(body, "url");
  if (!ver.length() || !url.length()) { setResult("Manifest is missing version/url."); return; }
  if (verNum(ver) <= verNum(FW_VERSION)) { setResult("Up to date (" FW_VERSION ", latest " + ver + ")."); return; }

  setResult("Installing " + ver + "...");
  otaBusy = true;
  NetworkClientSecure tls2;
  tls2.useBuiltinCACertBundle();
  httpUpdate.rebootOnUpdate(false);
  httpUpdate.setFollowRedirects(HTTPC_FORCE_FOLLOW_REDIRECTS);
  t_httpUpdate_return r = httpUpdate.update(tls2, url);
  if (r == HTTP_UPDATE_OK) {
    setResult("Installed " + ver + ", restarting.");
    delay(1000);
    ESP.restart();
  }
  otaBusy = false;
  setResult("Update failed: " + httpUpdate.getLastErrorString());
}

static void otaTask(void *) {
  // a new firmware that never gets online within 10 minutes is rolled back
  if (pendingVerify) {
    uint32_t t0 = millis();
    while (pendingVerify && millis() - t0 < 600000) vTaskDelay(pdMS_TO_TICKS(1000));
    if (pendingVerify) {
      logf("ota: new firmware never got online, rolling back");
      delay(500);
      esp_ota_mark_app_invalid_rollback_and_reboot();
    }
  }
  int lastDay = -1;
  uint32_t lastCheck = 0;
  for (;;) {
    vTaskDelay(pdMS_TO_TICKS(5000));
    bool due = false;
    if (cfg.autoUpdate && cfg.otaUrl.length()) {
      if (timeValid()) {
        time_t now = time(nullptr);
        struct tm t;
        localtime_r(&now, &t);
        if (t.tm_hour == 3 && t.tm_yday != lastDay) { due = true; lastDay = t.tm_yday; }
      } else if (millis() - lastCheck > 24UL * 3600 * 1000 && millis() > 3600000) {
        due = true;
      }
    }
    if (due) checkReq = true;          // a requested/nightly check waits until there is internet
    if (checkReq && internetOk()) {
      checkReq = false;
      lastCheck = millis();
      doCheck();
    }
  }
}

void otaStart() {
  esp_ota_img_states_t st;
  if (esp_ota_get_state_partition(esp_ota_get_running_partition(), &st) == ESP_OK && st == ESP_OTA_IMG_PENDING_VERIFY) {
    pendingVerify = true;
    logf("ota: running new firmware " FW_VERSION ", waiting for it to get online");
  }
  xTaskCreatePinnedToCore(otaTask, "ota", 8192, nullptr, 1, nullptr, 1);
}
