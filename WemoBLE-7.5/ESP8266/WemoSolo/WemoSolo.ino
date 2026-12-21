// SPDX-License-Identifier: GPL-3.0-or-later
// Wemos D1 mini. One ESP8266, no SPI companion.
#include "Beacon.h"
void setup(){wb::begin();}
void __attribute__((section(".irom0.text.loop"))) loop(){wb::poll();}
