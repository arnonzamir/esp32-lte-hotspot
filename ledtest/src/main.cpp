#include <Arduino.h>
void setup() {
  for (int p : {23, 22, 16}) { pinMode(p, OUTPUT); digitalWrite(p, LOW); }
  pinMode(18, OUTPUT); digitalWrite(18, HIGH);
  pinMode(19, OUTPUT); pinMode(21, OUTPUT);
  Serial.begin(115200);
}
void loop() {
  Serial.println("RGB WHITE FULL"); rgbLedWrite(32, 255, 255, 255); delay(2000);
  Serial.println("RGB RED FULL");   rgbLedWrite(32, 255, 0, 0); delay(2000);
  rgbLedWrite(32, 0, 0, 0);
  Serial.println("RED LED 1 (IO19)"); digitalWrite(19, LOW); digitalWrite(21, HIGH); delay(2000);
  Serial.println("RED LED 2 (IO21)"); digitalWrite(19, HIGH); digitalWrite(21, LOW); delay(2000);
  digitalWrite(19, HIGH); digitalWrite(21, HIGH);
  Serial.println("ALL OFF"); delay(1500);
}
