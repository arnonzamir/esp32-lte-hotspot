// DNS for hotspot clients. Online: forwards queries upstream. Offline: answers every name with the
// box's own address, so phones pop up the "no internet" explanation page (captive portal).
// Local names (hotspot, hotspot.lan, box.lan, wifi.lan) always resolve to the box.
#include "app.h"
// lwip after Arduino.h (INADDR_NONE clash)
#include <lwip/sockets.h>

static const char *LOCAL_NAMES[] = {"hotspot", "hotspot.lan", "box.lan", "wifi.lan", "hotspot.local"};

struct Pending {
  uint16_t newId, origId;
  sockaddr_in client;
  uint32_t t;
  bool used;
};
static Pending pend[32];
static uint16_t nextId = 1;

// LAN (wired share) clients seen recently, for the device count
struct Seen { uint32_t ip, t; };
static Seen lanSeen[16];

int ethLanClients() {
  if (cfg.ethMode != ETH_SHARE || !ethLinkUp()) return 0;
  int n = 0;
  for (auto &s : lanSeen) if (s.ip && millis() - s.t < 600000) n++;
  return n;
}
static void noteLan(uint32_t ip) {
  int freeSlot = -1, oldest = 0;
  for (int i = 0; i < 16; i++) {
    if (lanSeen[i].ip == ip) { lanSeen[i].t = millis(); return; }
    if (!lanSeen[i].ip && freeSlot < 0) freeSlot = i;
    if (lanSeen[i].t < lanSeen[oldest].t) oldest = i;
  }
  int i = freeSlot >= 0 ? freeSlot : oldest;
  lanSeen[i] = {ip, (uint32_t)millis()};
}

bool captiveMode() {
  bool anyUplink = cellHasIp() || ethUplinkReady();
  if (!anyUplink) return true;
  return !internetOk() && offlineSeconds() > 180;
}

// read the question name; returns offset after QNAME, or -1
static int readName(const uint8_t *p, int len, char *out, int outLen) {
  int i = 12, o = 0;
  while (i < len && p[i]) {
    int l = p[i++];
    if (l > 63 || i + l > len) return -1;
    if (o && o < outLen - 1) out[o++] = '.';
    for (int k = 0; k < l && o < outLen - 1; k++) out[o++] = tolower(p[i + k]);
    i += l;
  }
  out[o] = 0;
  return i < len ? i + 1 : -1;
}

static int answerSelf(uint8_t *buf, int qEnd, uint32_t selfIp, bool isA) {
  // turn the query into a response, keep the question, add one A record (or none for other types)
  buf[2] = 0x81;  // QR=1, opcode 0, RD=1
  buf[3] = 0x80;  // RA=1, rcode 0
  buf[6] = 0; buf[7] = isA ? 1 : 0;  // ANCOUNT
  buf[8] = buf[9] = buf[10] = buf[11] = 0;
  int n = qEnd + 4;  // QTYPE + QCLASS
  if (!isA) return n;
  const uint8_t rr[] = {0xC0, 0x0C, 0, 1, 0, 1, 0, 0, 0, 5, 0, 4};  // name ptr, A, IN, TTL 5s, len 4
  memcpy(buf + n, rr, sizeof rr);
  n += sizeof rr;
  memcpy(buf + n, &selfIp, 4);  // already network order
  return n + 4;
}

static void dnsTask(void *) {
  int srv = socket(AF_INET, SOCK_DGRAM, 0);
  int up = socket(AF_INET, SOCK_DGRAM, 0);
  sockaddr_in a = {};
  a.sin_family = AF_INET;
  a.sin_port = htons(53);
  a.sin_addr.s_addr = htonl(INADDR_ANY);
  if (bind(srv, (sockaddr *)&a, sizeof a) < 0) { logf("dns: bind failed"); vTaskDelete(nullptr); }

  sockaddr_in upstream[2] = {};
  for (auto &u : upstream) { u.sin_family = AF_INET; u.sin_port = htons(53); }
  upstream[0].sin_addr.s_addr = inet_addr("8.8.8.8");
  upstream[1].sin_addr.s_addr = inet_addr("1.1.1.1");
  int which = 0;

  static uint8_t buf[600];
  for (;;) {
    fd_set rd;
    FD_ZERO(&rd);
    FD_SET(srv, &rd);
    FD_SET(up, &rd);
    timeval tv = {1, 0};
    if (select(std::max(srv, up) + 1, &rd, nullptr, nullptr, &tv) <= 0) continue;

    if (FD_ISSET(srv, &rd)) {
      sockaddr_in from;
      socklen_t fl = sizeof from;
      int n = recvfrom(srv, buf, sizeof buf - 20, 0, (sockaddr *)&from, &fl);
      uint32_t src = ntohl(from.sin_addr.s_addr);
      bool fromAp = (src & 0xFFFFFF00) == 0xC0A80400;   // 192.168.4.x
      bool fromLan = (src & 0xFFFFFF00) == 0xC0A80500;  // 192.168.5.x
      if (n >= 17 && (fromAp || fromLan)) {
        if (fromLan) noteLan(from.sin_addr.s_addr);
        char name[128];
        int qEnd = readName(buf, n, name, sizeof name);
        if (qEnd > 0 && qEnd + 4 <= n) {
          uint16_t qtype = (buf[qEnd] << 8) | buf[qEnd + 1];
          bool local = false;
          for (auto ln : LOCAL_NAMES) if (!strcmp(name, ln)) local = true;
          uint32_t self = fromLan ? inet_addr(LAN_IP_STR) : inet_addr(AP_IP_STR);
          if (local || captiveMode()) {
            int len = answerSelf(buf, qEnd, self, qtype == 1);
            sendto(srv, buf, len, 0, (sockaddr *)&from, fl);
          } else {
            // forward: remember the client, rewrite the transaction id
            int slot = -1;
            for (int i = 0; i < 32; i++)
              if (!pend[i].used || millis() - pend[i].t > 5000) { slot = i; break; }
            if (slot >= 0) {
              Pending &p = pend[slot];
              p.used = true;
              p.origId = (buf[0] << 8) | buf[1];
              p.newId = nextId++;
              if (!nextId) nextId = 1;
              p.client = from;
              p.t = millis();
              buf[0] = p.newId >> 8;
              buf[1] = p.newId & 0xFF;
              sendto(up, buf, n, 0, (sockaddr *)&upstream[which], sizeof upstream[which]);
            }
          }
        }
      }
    }

    if (FD_ISSET(up, &rd)) {
      int n = recv(up, buf, sizeof buf, 0);
      if (n >= 12) {
        uint16_t id = (buf[0] << 8) | buf[1];
        for (auto &p : pend)
          if (p.used && p.newId == id) {
            buf[0] = p.origId >> 8;
            buf[1] = p.origId & 0xFF;
            sendto(srv, buf, n, 0, (sockaddr *)&p.client, sizeof p.client);
            p.used = false;
            break;
          }
      }
    }

    // if many queries time out, switch upstream server
    int stale = 0;
    for (auto &p : pend) if (p.used && millis() - p.t > 3000) { stale++; p.used = false; }
    if (stale >= 3) which ^= 1;
  }
}

void dnsStart() { xTaskCreatePinnedToCore(dnsTask, "dns", 4096, nullptr, 3, nullptr, 0); }
