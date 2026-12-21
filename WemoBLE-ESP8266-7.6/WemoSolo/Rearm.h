// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <stdint.h>
namespace auto75 {
// This deadline controls availability for NEW connections only.
constexpr uint32_t remainingMs(uint32_t start,uint32_t now,bool repeat) {
 const uint32_t limit=repeat?300000u:120000u;
 const uint32_t used=now-start;
 return used<limit?limit-used:0;
}
constexpr bool rearm(bool enabled,uint32_t left,bool stop,bool healthy){
 return enabled&&left>0&&!stop&&healthy;
}
}
