// SPDX-License-Identifier: GPL-3.0-or-later
// WemoBLE 7.6 - ESP8266 D1 mini, ESP8266 Arduino core 3.1.2.
// Tools > CPU Frequency > 160 MHz
// Tools > MMU > 16KB cache + 48KB IRAM (IRAM)
// Critical radio routines carry IRAM_ATTR in the source.
#include "BuildSettings.h"
#include "Beacon.h"

void setup() { wb::begin(); }
void __attribute__((section(".irom0.text.loop"))) loop() { wb::poll(); }
