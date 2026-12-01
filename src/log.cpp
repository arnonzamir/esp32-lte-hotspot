#include <stdarg.h>
#include <time.h>

#include "app.h"

static const int LOG_LINES = 80;
static String ring[LOG_LINES];
static int head = 0, count = 0;
static SemaphoreHandle_t mux = nullptr;
static void ensureMux() {
  if (!mux) mux = xSemaphoreCreateMutex();
}

void logf(const char *fmt, ...) {
  char msg[200];
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(msg, sizeof msg, fmt, ap);
  va_end(ap);

  char stamp[24];
  time_t now = time(nullptr);
  if (timeValid()) {
    struct tm t;
    localtime_r(&now, &t);
    strftime(stamp, sizeof stamp, "%m-%d %H:%M:%S", &t);
  } else {
    snprintf(stamp, sizeof stamp, "+%lus", (unsigned long)(millis() / 1000));
  }
  Serial.printf("[%s] %s\n", stamp, msg);

  ensureMux();
  xSemaphoreTake(mux, portMAX_DELAY);
  ring[head] = String(stamp) + " " + msg;
  head = (head + 1) % LOG_LINES;
  if (count < LOG_LINES) count++;
  xSemaphoreGive(mux);
}

String logDump() {
  String out;
  ensureMux();
  xSemaphoreTake(mux, portMAX_DELAY);
  int start = (head - count + LOG_LINES) % LOG_LINES;
  for (int i = 0; i < count; i++) {
    out += ring[(start + i) % LOG_LINES];
    out += '\n';
  }
  xSemaphoreGive(mux);
  return out;
}
