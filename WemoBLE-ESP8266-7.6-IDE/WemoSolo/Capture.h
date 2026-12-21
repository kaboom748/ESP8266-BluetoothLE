// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// Included inside namespace wb. Lower DRAM is owned by E20 from ARM until
// disarm. This function must stay in IRAM, and the CPU stack in upper DRAM.
constexpr uint32_t E20=0x3ff20e20,E24=E20+4,E4C=0x3ff20e4c;
constexpr uint32_t ARM=1u<<31,TR=1u<<19,FIN=1u<<18, WORDS=8192;
static unsigned IRAM_ATTR __attribute__((noinline)) sampleBlock(){
  const uint32_t cfg=(WORDS+1)|0x8000;
  uint32_t t=tick();
  wr(E20,cfg);wr(E20,cfg|ARM);
  wr(E20,cfg|ARM|TR);wr(E20,cfg|ARM);
  while(!(rd(E20)&FIN)){
    if(tick()-t>48000){wr(E20,0);return 1;}
  }
  uint32_t status=rd(E24);wr(E20,cfg);
  if((rd(E20)&ARM)||status!=(((WORDS+1)<<16)|WORDS))return 2;
  return 0;
}
static bool canCapture(){
  uint32_t onStack;
  return safe && quiet() && uint32_t(&ram)==0x3ffe8000u && uint32_t(&onStack)>=0x3fff0000u;
}
static bool receiver(unsigned ch){
  mode=ch;
  ram.raw[WORDS]=0x16487531;
  return canCapture() && prepare(true);
}
static bool releaseRadio(){
  wifi_set_opmode_current(NULL_MODE);delay(24);
  if(wifi_get_opmode()!=NULL_MODE||!quiet()||ram.raw[WORDS]!=0x16487531)safe=false;
  return safe;
}
// The interrupt level is saved by the caller. E20 cannot coexist with a
// CPU access to the first 32 KiB bank. All state touched while armed lives
// either in registers, IRAM or upper DRAM.
struct Window {
  uint32_t mac,rx,p,ctrl,l,a,b,f;
  bool open(unsigned gain){
    mac=rd(MAC);rx=rd(RX);p=rd(PC);ctrl=rd(E20);l=rd(E4C);
    wr(MAC,0);wr(RX,rx|(1u<<27));wr(PC,p|1);
    a=pbget(2,1);b=pbget(3,1);f=pbget(3,2);
    unsigned g=6u|(gain<<3);
    bool ok=pbput(2,1,0x1c6)&&pbput(3,1,0x60)&&pbput(3,2,g)&&
      pbget(2,1)==0x1c6&&pbget(3,1)==0x60&&pbget(3,2)==g;
    wr(E4C,0x03020100);
    return ok;
  }
  bool close(){
    wr(E20,ctrl&~(ARM|TR|FIN));wr(E4C,l);
    bool ok=pbput(2,1,a);ok=pbput(3,1,b)&&ok;ok=pbput(3,2,f)&&ok;
    ok=ok&&pbget(2,1)==a&&pbget(3,1)==b&&pbget(3,2)==f&&rd(E4C)==l&&!(rd(E20)&ARM);
    wr(RX,rx);wr(PC,p&~2u);wr(MAC,mac);
    if(!ok||ram.raw[WORDS]!=0x16487531)safe=false;
    return safe;
  }
};
#include "Receiver.h"
