#pragma once
#include <Arduino.h>

#ifndef FW_VERSION
#define FW_VERSION "0.0.0-dev"
#endif

#define AP_IP_STR "192.168.4.1"
#define LAN_IP_STR "192.168.5.1"
#define TZ_ISRAEL "IST-2IDT,M3.4.4/26,M10.5.0"

// ---------------- settings (config.cpp) ----------------
enum EthMode : uint8_t { ETH_OFF = 0, ETH_IN = 1, ETH_SHARE = 2 };

struct Settings {
  String ssid, pass, apn;
  uint8_t ethMode;
  String adminPin;
  String ownerPhone;   // SMS commands accepted only from this number; alerts go here
  String helperName;   // shown to the user: "Need help? Call <name>"
  String otaUrl;       // manifest JSON: {"version":"1.2.3","url":"https://.../firmware.bin"}
  bool autoUpdate;
  String lang;         // "he" or "en"
  bool sound;
  uint8_t volume;      // 1..3
  uint8_t quietFrom, quietTo;  // hours, local time
  uint8_t ledLevel;    // 1..3
};
extern Settings cfg;
void loadSettings();
void saveSettings();

// ---------------- log (log.cpp) ----------------
void logf(const char *fmt, ...);
String logDump();

// ---------------- cellular (cell.cpp) ----------------
enum CellState { CELL_OFF, CELL_STARTING, CELL_NO_SIM, CELL_SEARCHING, CELL_DENIED, CELL_CONNECTING, CELL_ONLINE, CELL_ERROR };
struct CellInfo {
  CellState state;
  int csq;          // 0..31, 99 unknown
  char op[32];
  char tech[16];
  char ip[16];
  char imei[20];
  char iccid[24];
  char phone[20];
  uint32_t upSince;
};
CellInfo cellInfo();  // thread-safe copy
const char *cellStateName(CellState s);
int signalBars(int csq);  // 0..5
void cellStart();
void cellRequestReconnect();
void cellRequestPowerCycle();
bool cellHasIp();
void smsQueue(const String &to, const String &text);
bool phoneMatchesOwner(const String &num);

// ---------------- ethernet (eth.cpp) ----------------
void ethStart();
bool ethLinkUp();
bool ethUplinkReady();  // ETH_IN mode with an IP
String ethIpStr();
int ethLanClients();
void pickDefaultRoute();
void ethMarkBad(uint32_t ms);

// ---------------- DNS (dnsd.cpp) ----------------
void dnsStart();
bool captiveMode();

// ---------------- health (health.cpp) ----------------
void healthStart();
bool internetOk();
bool everOnline();
uint32_t offlineSeconds();
const char *uplinkName();  // "cellular", "ethernet" or ""

enum Overall { OV_CONNECTING, OV_ONLINE, OV_OFFLINE, OV_NEEDS_HUMAN, OV_UPDATING };
Overall overall();

// ---------------- sound / light ----------------
enum Sound { SND_HELLO, SND_ONLINE, SND_OFFLINE, SND_CLICK, SND_TEST };
void soundStart();
void play(Sound s, bool ignoreQuiet = false);
bool quietNow();
bool timeValid();
void ledStart();

// ---------------- OTA (ota.cpp) ----------------
void otaStart();
void otaRequestCheck();       // async check (+install if newer)
void otaMarkHealthy();
extern volatile bool otaBusy;
String otaLastResult();

// ---------------- web (web.cpp) ----------------
void webStart();
void webLoop();
int wifiClientCount();
extern volatile uint32_t fixingUntil;  // millis when the user-triggered fix is expected to finish
