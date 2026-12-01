// Buzzer melodies (gentle, never repeating, silent in quiet hours) and the RGB status light.
#include <math.h>
#include <time.h>

#include "app.h"
#include "board.h"

// ---------------- time helpers ----------------
bool timeValid() { return time(nullptr) > 1700000000; }

bool quietNow() {
  if (!timeValid()) return false;
  time_t now = time(nullptr);
  struct tm t;
  localtime_r(&now, &t);
  int h = t.tm_hour, a = cfg.quietFrom, b = cfg.quietTo;
  if (a == b) return false;
  return a < b ? (h >= a && h < b) : (h >= a || h < b);
}

// ---------------- sound ----------------
struct Note { uint16_t f, ms; };
static const Note M_HELLO[] = {{2349, 90}, {0, 0}};
static const Note M_ONLINE[] = {{2093, 130}, {0, 40}, {2637, 130}, {0, 40}, {3136, 260}, {0, 0}};
static const Note M_OFFLINE[] = {{3136, 160}, {0, 60}, {2349, 320}, {0, 0}};
static const Note M_CLICK[] = {{2637, 40}, {0, 0}};
static const Note M_TEST[] = {{2093, 130}, {0, 40}, {2637, 130}, {0, 40}, {3136, 260}, {0, 200}, {3136, 160}, {0, 60}, {2349, 320}, {0, 0}};
static const Note *MELODIES[] = {M_HELLO, M_ONLINE, M_OFFLINE, M_CLICK, M_TEST};

static QueueHandle_t soundQ;

void play(Sound s, bool ignoreQuiet) {
  if (!soundQ) return;
  if (!ignoreQuiet && (!cfg.sound || quietNow())) return;
  xQueueSend(soundQ, &s, 0);
}

static void soundTask(void *) {
  ledcAttach(PIN_BUZZ, 2000, 10);
  ledcWrite(PIN_BUZZ, 0);
  Sound s;
  for (;;) {
    if (xQueueReceive(soundQ, &s, portMAX_DELAY) != pdTRUE) continue;
    uint32_t duty = cfg.volume >= 3 ? 512 : cfg.volume == 2 ? 120 : 30;  // 10-bit; 512 = loudest
    for (const Note *n = MELODIES[s]; n->ms; n++) {
      if (n->f) {
        ledcWriteTone(PIN_BUZZ, n->f);
        ledcWrite(PIN_BUZZ, duty);
      } else {
        ledcWrite(PIN_BUZZ, 0);
      }
      vTaskDelay(pdMS_TO_TICKS(n->ms));
    }
    ledcWrite(PIN_BUZZ, 0);
  }
}

void soundStart() {
  soundQ = xQueueCreate(4, sizeof(Sound));
  xTaskCreatePinnedToCore(soundTask, "sound", 2048, nullptr, 2, nullptr, 1);
}

// ---------------- LED ----------------
// boot: white breathing | connecting/offline: amber breathing | online: green (dims after 2 min)
// needs a human: red slow pulse | updating: blue breathing
static void ledTask(void *) {
  Overall last = OV_CONNECTING;
  uint32_t since = millis();
  const uint32_t bootUntil = millis() + 8000;
  for (;;) {
    Overall o = overall();
    if (o != last) {
      if (o == OV_NEEDS_HUMAN) play(SND_OFFLINE);
      last = o;
      since = millis();
    }
    float maxB = cfg.ledLevel >= 3 ? 90 : cfg.ledLevel == 2 ? 45 : 18;
    float phase = (millis() % 3000) / 3000.0f;           // 3 s breathing cycle
    float breath = 0.15f + 0.85f * (0.5f - 0.5f * cosf(phase * 2 * PI));
    float r = 0, g = 0, b = 0, k = 1;
    if (millis() < bootUntil && o == OV_CONNECTING) { r = g = b = 1; k = breath; }
    else switch (o) {
      case OV_ONLINE: {
        g = 1;
        bool calm = millis() - since > 120000 || quietNow();
        k = calm ? (3.0f / maxB) : 1;  // faint glow once things are stable
        break;
      }
      case OV_CONNECTING:
      case OV_OFFLINE: r = 1; g = 0.45f; k = breath; break;
      case OV_NEEDS_HUMAN: {
        r = 1;
        float p = (millis() % 4000) / 4000.0f;
        k = 0.1f + 0.9f * (0.5f - 0.5f * cosf(p * 2 * PI));
        break;
      }
      case OV_UPDATING: b = 1; k = breath; break;
    }
    if (quietNow() && o != OV_ONLINE) k *= 0.35f;  // softer at night
    float v = maxB * k;
    rgbLedWrite(PIN_RGB, (uint8_t)(r * v), (uint8_t)(g * v), (uint8_t)(b * v));
    vTaskDelay(pdMS_TO_TICKS(40));
  }
}

void ledStart() { xTaskCreatePinnedToCore(ledTask, "led", 3072, nullptr, 1, nullptr, 1); }
