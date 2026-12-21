// ESP32-C5 BLE central and time-limited active scanner for WEMO8266. Arduino-ESP32 3.3.12, UART0 at 115200.
// Uses the ESP-IDF host bundled with each target. No third-party libraries.
#include <Arduino.h>
#include "src/Observer.h"

void setup() {
  Serial0.begin(115200);
  delay(150);
  observerInit();
}

void loop() {
  observerPoll();
  delay(2);
}


