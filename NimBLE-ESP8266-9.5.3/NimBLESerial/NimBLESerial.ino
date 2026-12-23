// SPDX-License-Identifier: GPL-3.0-or-later
// Identical sketch on both boards. Arduino selects NimBLE by architecture.
#include <Arduino.h>
#include <NimBLEDevice.h>
#include <EEPROM.h>
#include "Protocol.h"

void setup() { bridge86::begin(); }
void loop() { bridge86::poll(); }
