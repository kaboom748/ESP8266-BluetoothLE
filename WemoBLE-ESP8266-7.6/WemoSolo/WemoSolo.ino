// SPDX-License-Identifier: GPL-3.0-or-later
// WemoBLE 7.6 • Wemos D1 mini, ESP8266, no SPI companion.
// Use the included rebuild.py. This target needs special IRAM placement,
// the SDK specified there and the E20 capture bank at 0x3ffe8000.
#include "Beacon.h"
void setup(){wb::begin();}
void __attribute__((section(".irom0.text.loop"))) loop(){wb::poll();}
