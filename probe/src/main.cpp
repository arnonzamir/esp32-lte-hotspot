// AT passthrough for the A7670C. Powers the modem on only if it is not already answering.
#include <Arduino.h>

#define CELL_TX 26
#define CELL_RX 27
#define CELL_PWRKEY 2
#define CELL_NRESET 5
#define CELL_DTR 25

static bool alive() {
  for (int i = 0; i < 3; i++) {
    while (Serial1.available()) Serial1.read();
    Serial1.print("AT\r\n");
    String r; uint32_t t0 = millis();
    while (millis() - t0 < 300) while (Serial1.available()) r += (char)Serial1.read();
    if (r.indexOf("OK") >= 0) return true;
  }
  return false;
}

void setup() {
  for (int p : {23, 22, 16}) { pinMode(p, OUTPUT); digitalWrite(p, LOW); }
  pinMode(18, OUTPUT); digitalWrite(18, HIGH);
  pinMode(CELL_NRESET, OUTPUT); digitalWrite(CELL_NRESET, LOW);
  pinMode(CELL_PWRKEY, OUTPUT); digitalWrite(CELL_PWRKEY, LOW);
  pinMode(CELL_DTR, OUTPUT); digitalWrite(CELL_DTR, LOW);
  Serial.begin(115200);
  Serial1.begin(115200, SERIAL_8N1, CELL_RX, CELL_TX);
  delay(200);
  if (!alive()) {
    Serial.println("#modem off -> PWRKEY");
    digitalWrite(CELL_PWRKEY, HIGH); delay(1000); digitalWrite(CELL_PWRKEY, LOW);
    uint32_t t0 = millis();
    while (!alive() && millis() - t0 < 20000) delay(500);
  }
  if (!alive()) {
    Serial.println("#power cycle");
    digitalWrite(CELL_PWRKEY, HIGH); delay(3500); digitalWrite(CELL_PWRKEY, LOW);
    delay(6000);
    digitalWrite(CELL_PWRKEY, HIGH); delay(1000); digitalWrite(CELL_PWRKEY, LOW);
    uint32_t t0 = millis();
    while (!alive() && millis() - t0 < 25000) delay(500);
  }
  Serial.println("#READY");
}

void loop() {
  while (Serial.available()) Serial1.write(Serial.read());
  while (Serial1.available()) Serial.write(Serial1.read());
}
