// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
namespace profiles {
using v7::profile::Profile;
using v7::profile::Item;
using v7::profile::shortId;
static const Profile factory PROGMEM = {
 1,4,7,"NimBLE91",{
  {{0x0a,0x18},"Device Information"},
  {{0x0f,0x18},"Battery Service"},
  {{0x1a,0x18},"Environmental Sensing"},
  {{0x01,0xd6,0x2c,0x05,0x83,0xdc,0xe9,0x91,0x54,0x4a,0xaf,0x35,0x01,0x00,0x56,0x82},"Data Exchange"}
 },{
  {{0x29,0x2a},0,1,2,6,15,"WemoBLE Project","Manufacturer",""},
  {{0x24,0x2a},0,2,2,6,6,"NimBLE","Model Number",""},
  {{0x26,0x2a},0,3,2,6,5,"9.1.2","Firmware Revision",""},
  {{0x19,0x2a},1,4,18,2,1,{100},"Battery Level","%"},
  {{0x6e,0x2a},2,5,18,8,2,{0xca,8},"Temperature","\xc2\xb0" "C"},
  {{0x6f,0x2a},2,6,18,9,2,{0x94,0x11},"Humidity","%"},
  {{0x01,0xd6,0x2c,0x05,0x83,0xdc,0xe9,0x91,0x54,0x4a,0xaf,0x35,0x02,0x00,0x56,0x82},
   3,7,62,6,8,"NimBLE91","Message",""}
 }
};
static Profile& current(){return v7::profile::active;}
static uint32_t checksum(const Profile& p){
 const auto *b=reinterpret_cast<const uint8_t*>(&p);
 uint32_t h=2166136261u;
 for(unsigned i=0;i<sizeof(p);++i)h=(h^b[i])*16777619u;
 return h;
}
}
