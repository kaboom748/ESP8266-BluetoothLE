// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "Bus.h"
#include <flash_hal.h>
#include "Gatt.h"
#include "Link.h"
#include "Procedure.h"
#include "BleWave.h"
#include "SoloRx.h"
namespace wb {
// Adapted from the V16/ISB PBUS driver. The Wi-Fi SDK establishes clock,
// antenna and gain calibration. MAC traffic is inhibited during each burst.
constexpr uint32_t rate=2000000,slot=F_CPU/rate;
constexpr unsigned maxPairs=BleWave::MAX_AIR*8u*(rate/1000000u);
static uint8_t ad[31]={2,1,4,9,9,'W','E','M','O','8','2','6','6'};
static unsigned adLen=13,count=BleWave::AIR_BITS*(rate/1000000u);
static uint8_t peer[6]={2,0xef,0xbe,0x66,0x82,0xc2};
constexpr unsigned channels[3]={2402,2426,2480};
constexpr int trimHz=0;
struct Command { uint32_t a,b; };
// Half-duplex. Reserve E20's entire memory bank, reusing its space for
// the three precomputed command sequences while broadcasting.
union Buffer { volatile uint32_t raw[8192+2]; Command seq[3][maxPairs]; };
static Buffer ram __attribute__((section(".data"),used,aligned(4)))={{0x5258424c}};
// Volatile settings. Default to the normal ROM TX path. ASK is part of TONE1/2
// and does not scale the bank-2 PBUS samples used by this transmitter.
static unsigned desiredIQ=40;
static bool sdkPath=true;
static constexpr uint32_t pathData[2][5]={{129,63,127,127,20},{1,95,127,127,20}};

static uint8_t requestedApwr=0,txScale=0;
constexpr uint8_t analogWord(unsigned n){return n<64u?0u:uint8_t(63u-n);}
static_assert(analogWord(127)==192 && analogWord(63)==0 && analogWord(0)==0);

static unsigned cx,cy,radius,completed,cycles,late,peak,issued,sent;
static uint32_t cfg[3],lastSDM,lastEvent,interval;
static int offsets[3],skew=145,polarity=1;
static unsigned mode,remaining,anchor;
static bool safe,active;
static bool IRAM_ATTR quiet(){
  return !((rd(T1)|rd(T2)|rd(T3))&GATE) && !(rd(PC)&2) && !(rd(PS)&DONE)
     && !(rd(0x3ff20e20)&0x80000000u) && !rd(0x3ff20e28);
}
static unsigned IRAM_ATTR sdm(){return ir(99,0,3)*65536u+ir(99,0,4)*256u+ir(99,0,5);}
static bool IRAM_ATTR lock(){
  uint32_t t=tick();
  while(!(ir(98,1,7)&128)){if(ioBad||tick()-t>160000)return false;}
  return !ioBad;
}
// Select a nearby Wi-Fi synthesizer reference. The signed SDK offset uses
// 1/1024 MHz steps. Read back the real divider rather than hardcoding CFO.
static bool tune(unsigned n,bool first,bool receive=false){
  int target=channels[n]-(receive?1:0);
  int base=n==0?2412:n==1?2427:2472;
  set_rf_freq_offset(1,base,(target-base)*1024);
  delayMicroseconds(55);
  if(!lock() || !quiet())return false;
  unsigned value=sdm();
  if(ioBad)return false;
  if(first){
    int64_t num=int64_t(target)*1000000*262144-int64_t(value+2097152)*78000000;
    if(llabs(num)>int64_t(1800)*262144)return false;
    cfg[n]=value;
    offsets[n]=trimHz+int((num+(num<0?-131072:131072))/262144);
  }
  lastSDM=value;
  return value==cfg[n];
}
static bool prepare(bool receive=false){
  ioBad=0;
  if(!safe||!quiet())return false;
  if(wifi_fpm_get_sleep_type()!=NONE_SLEEP_T){wifi_fpm_do_wakeup();wifi_fpm_close();}
  wifi_station_set_reconnect_policy(false);
  if(!wifi_set_opmode_current(STATION_MODE))return false;
  wifi_station_disconnect();delay(30);wifi_station_disconnect();
  anchor=mode==37?1:mode==39?13:4;
  if(!wifi_set_sleep_type(NONE_SLEEP_T)||(wifi_get_channel()!=anchor&&!wifi_set_channel(anchor)))return false;
  delay(40);
  if(wifi_get_channel()!=anchor || wifi_get_opmode()!=STATION_MODE ||
     wifi_station_get_connect_status()!=STATION_IDLE || uint32_t(g_phyFuns)!=0x3fffc734u)return false;
  const int nominal=int(int64_t(2407+5*anchor)*262144/78)-2097152;
  const unsigned before=sdm();
  if(ioBad||(abs(int(before)-nominal)>96&&(!lastSDM||before!=lastSDM)))return false;
  cx=chip6_sleep_params[10];cy=chip6_sleep_params[11];
  if(cx<16||cx>111||cy<16||cy>111)return false;
  count=(16u+adLen)*8u*(rate/1000000u);
  radius=desiredIQ;
  for(unsigned u:{cx,cy,127u-cx,127u-cy})if(radius>u)radius=u;
  for(unsigned n=0;n<3;n++)if(!mode||mode==37+n){
    if(!tune(n,true,receive))return false;
    if(receive)return true;
    if(BleWave::generate(37+n,rate,offsets[n],skew,radius,
      [n](unsigned j,int i,int q){
        // Bank 2, destinations 0 and 1. Negative Q reflects the analog axis.
        ram.seq[n][j]={uint32_t((int(cx)+i)<<5),uint32_t(((int(cy)-polarity*q)<<5)|4)};
      },ad,adLen)!=count)return false;
    yield();
  }
  return true;
}
static inline __attribute__((always_inline)) unsigned now(){
  unsigned t;asm volatile("rsr.ccount %0":"=a"(t)::"memory");return t;
}
static unsigned packetEnd;
static bool IRAM_ATTR __attribute__((noinline)) push(const Command *seq0, unsigned fixed=0, bool absolute=false){
  const uint32_t lane=(rd(PC)&0xffff0001u)|(2u<<14);
  uint32_t base=absolute?fixed:now()+320u,t=base,maximum=0,missed=0;
  packetEnd=base+slot*count;
  if(absolute && int32_t(now()-base)>=0)return false;
  unsigned k=0;
  for(;k<count;++k){
    uint32_t x=lane|seq0[k].a, y=lane|seq0[k].b, z;
    while(int32_t((z=now())-t)<0){}
    wr(PC,x|2);wr(PC,x);wr(PC,y|2);wr(PC,y);
    unsigned slip=z-t;
    if(slip>maximum)maximum=slip;
    t+=slot;
    if(slip>=slot){++missed;break;}
  }
  while(int32_t(now()-t)<0){}
  uint32_t end=now();
  uint32_t x=lane|(cx<<5),y=lane|(cy<<5)|4;
  wr(PC,x|2);wr(PC,x);wr(PC,y|2);wr(PC,y);
  issued=k;cycles=end-base;late=missed;peak=maximum;
  return k==count&&!missed;
}
static bool burst(unsigned n){
  if(!tune(n,false))return false;
  uint32_t flags=xt_rsil(15),mac=rd(MAC),rx=rd(RX),saved=rd(PC);
  wr(MAC,0);wr(RX,rx|(1u<<27));wr(PC,saved|1);
  unsigned x=pbget(0,2),y=pbget(1,2);
  uint8_t a9=ir(119,0,9),c28=ir(119,0,28),c21=ir(124,1,21);
  unsigned ids[]={2,7,1,6,0},back[5];const auto& vals=pathData[sdkPath];
  for(int j=0;j<5;j++)back[j]=pbget(ids[j],1);
  iw(119,0,9,txScale);iw(119,0,28,c28|64);iw(124,1,21,c21|1);
  bool good=!ioBad&&ir(119,0,9)==txScale&&ir(119,0,28)==(c28|64)&&ir(124,1,21)==(c21|1);
  for(int j=0;j<5&&good;++j)good=pbput(ids[j],1,vals[j])&&pbget(ids[j],1)==vals[j];
  good=good&&pbput(0,2,cx)&&pbput(1,2,cy)&&pbget(0,2)==cx&&pbget(1,2)==cy;
  if(good&&!ioBad)good=push(ram.seq[n]);else good=false;
  uint32_t t=tick();
  while(rd(PS)&DONE)if(tick()-t>4000){good=false;break;}
  bool restored=pbput(0,2,x);
  restored=pbput(1,2,y)&&restored;
  for(int j=4;j>=0;--j)restored=pbput(ids[j],1,back[j])&&restored;
  iw(119,0,9,a9);iw(119,0,28,c28);iw(124,1,21,c21);
  for(int j=0;j<5;++j)restored=restored&&pbget(ids[j],1)==back[j];
  restored=restored&&pbget(0,2)==x&&pbget(1,2)==y&&ir(119,0,9)==a9&&ir(119,0,28)==c28&&ir(124,1,21)==c21&&!ioBad;
  wr(PC,saved&~2u);wr(RX,rx);wr(MAC,mac);
  restored=restored&&quiet();
  xt_wsr_ps(flags);
  if(!restored)safe=false;
  if(good&&restored){++sent;return true;}
  return false;
}
static void status(){
  Serial.printf_P(PSTR("STATUS WemoBLE safe=%u cpu=%u sdk=%s active=%u ch=%u events=%u tx=%u pairs=%u ticks=%u peak=%u late=%u center=%u,%u radius=%u skew=%d sign=%d io=%u mode=%u solo=1 v=7 heap=%u rxmax=27 phone=1 rev=7.6 auto=1 notify=1 full=1 txiq=%u exp=2 apwr=%u reg9=%u path=%u\n"),
    safe,ESP.getCpuFreqMHz(),system_get_sdk_version(),active,mode,completed,sent,issued,cycles,peak,late,cx,cy,radius,skew,polarity,ioBad,wifi_get_opmode(),ESP.getFreeHeap(),desiredIQ,requestedApwr,txScale,unsigned(sdkPath));
}
static void end(const char *result){
  active=false;
  wifi_set_opmode_current(NULL_MODE);delay(25);
  if(wifi_get_opmode()!=NULL_MODE||!quiet()){safe=false;result="ERR RESTORE";}
  Serial.printf_P(PSTR("%s events=%u tx=%u\n"),result,completed,sent);
  status();
}
#include "Capture.h"
#include "Estimator.h"
static bool fromHex(const char* s, uint8_t *out, unsigned n) {
  if(strlen(s)!=2*n || !n)return false;
  for(unsigned j=0;j<2*n;++j){
    unsigned v=s[j];
    if(v>='0' && v<='9')v-='0';
    else if(v>='A' && v<='F')v=v-'A'+10;
    else if(v>='a' && v<='f')v=v-'a'+10;
    else return false;
    if(j&1u)out[j/2]|=v;else out[j/2]=v<<4;
  }
  return true;
}
static void showAD(){
  Serial.printf_P(PSTR("OK DATA bytes=%u air_us=%u ad="),adLen,(16+adLen)*8);
  for(unsigned j=0;j<adLen;++j)Serial.printf_P(PSTR("%02X"),ad[j]);
  Serial.println();
}
#include "Active.h"
#include "Config.h"
#include "Connect.h"
static void command(char *s){
  if(!strcmp(s,"STATUS")){status();return;}
  if(!strcmp(s,"STOP")){end("OK STOP");return;}
  if(active){Serial.println(F("ERR BUSY"));return;}
  if(profiles::command(s)||profiles::reg(s,conn::link.db,false))return;
  if(!strcmp(s,"TXPATH IQ")||!strcmp(s,"TXPATH ROM")){
    if(!safe||!quiet()){Serial.println(F("ERR STATE"));return;}
    sdkPath=(s[7]=='R');
    Serial.println(sdkPath?"OK TXPATH ROM":"OK TXPATH IQ");
    return;
  }
  if(!strncmp(s,"APWR ",5)){
    unsigned a=0;char tail=0;
    if(sscanf(s+5,"%u%c",&a,&tail)!=1||(a!=127&&a!=111&&a!=95&&a!=79&&a!=63&&a!=0)){
      Serial.println(F("ERR APWR"));return;
    }
    if(!safe||!quiet()){Serial.println(F("ERR STATE"));return;}
    // Verify the fitted chip's ROM transfer with the tone generators off.
    // No radio packet is sent by this command. Restore the saved state
    // before returning. A burst applies the checked byte, then restores it.
    mode=37;completed=sent=0;
    if(!prepare()||!quiet()||!safe){end("ERR PREP");return;}
    using Scale=uint8_t(*)(uint8_t);
    uint32_t ps=xt_rsil(15),mac=rd(MAC);
    wr(MAC,0);
    uint8_t old=ir(119,0,9);
    uint8_t rem=ioBad?255:reinterpret_cast<Scale>(0x4000678c)(uint8_t(a));
    uint8_t v=ir(119,0,9);
    iw(119,0,9,old);
    bool restored=ir(119,0,9)==old&&!ioBad;
    wr(MAC,mac);xt_wsr_ps(ps);
    if(!restored||!quiet()){safe=false;end("ERR RESTORE");return;}
    if(v!=analogWord(a)||rem!=(a<64?a:63)){end("ERR SCALE");return;}
    requestedApwr=a;txScale=v;
    Serial.printf_P(PSTR("OK APWR %u reg9=%u remainder=%u tones=off\n"),a,v,rem);
    end("OK IDLE");return;
  }
  if(!strncmp(s,"TXIQ ",5)){
    if(!safe||!quiet()){Serial.println(F("ERR STATE"));return;}
    if(!strcmp(s+5,"26"))desiredIQ=26;
    else if(!strcmp(s+5,"31"))desiredIQ=31;
    else if(!strcmp(s+5,"36"))desiredIQ=36;
    else if(!strcmp(s+5,"40"))desiredIQ=40;
    else{Serial.println(F("ERR TXIQ"));return;}
    Serial.printf_P(PSTR("OK TXIQ %u\n"),desiredIQ);return;
  }
  if(!strcmp(s,"PHONEAUTO")){conn::serve(true,false,false,true);return;}
  if(!strcmp(s,"PHONEFULL")){conn::serve(true,true,true);return;}
  if(!strcmp(s,"PHONE")||!strcmp(s,"PHONE37")){conn::serve(true,s[5]!=0);return;}
  if(!strcmp(s,"GATT")){conn::serve();return;}
  if(!strcmp(s,"DUMP")){dump();return;}
  if(!strcmp(s,"DATA -")){adLen=0;showAD();return;}
  if(!strcmp(s,"CLOCK")){diagnose(0x88,0x91);return;}
  if(!strcmp(s,"CLOCK20")){diagnose(0x48,0x91);return;}
  if(!strcmp(s,"EST")){estimator();return;}
  if(!strcmp(s,"DATA?")){showAD();return;}
  if(!strncmp(s,"NAME ",5)){
    unsigned len=strlen(s+5);
    if(!len||len>26){Serial.println(F("ERR NAME"));return;}
    adLen=len+5;
    ad[0]=2; ad[1]=1; ad[2]=4; ad[3]=1+len; ad[4]=9;
    memcpy(ad+5,s+5,len);showAD();return;
  }
  if(!strncmp(s,"DATA ",5)){
    uint8_t tmp[31];unsigned len=strlen(s+5)/2;
    if(len>31||!fromHex(s+5,tmp,len)){Serial.println(F("ERR HEX"));return;}
    for(unsigned pos=0;pos<len;){
      unsigned n=tmp[pos++];
      if(!n||pos+n>len){Serial.println(F("ERR AD_LENGTH"));return;}
      pos+=n;
    }
    memcpy(ad,tmp,len);adLen=len;showAD();return;
  }
  if(!strncmp(s,"PEER ",5)){
    uint8_t tmp[6];
    if(!fromHex(s+5,tmp,6)){Serial.println(F("ERR PEER"));return;}
    for(unsigned k=0;k<6;++k)peer[k]=tmp[5-k];
    proof.ch=0;Serial.println(F("OK PEER"));return;
  }
  unsigned ch=0,reps=0;char tail=0;
  const bool open=!strncmp(s,"DISCOVER ",9);
  if((open||!strncmp(s,"SCANADV ",8))&&sscanf(s+(open?9:8),"%u %u %c",&ch,&reps,&tail)==2&&(ch==0||(ch>=37&&ch<=39))&&reps>=1&&reps<=600){
    exchange(ch,reps,open);return;
  }
  // Default to W8 estimator-triggered, half-clock E20. Other profiles are for comparison.
  unsigned grade=4;
  int fields=sscanf(s,"LISTEN %u %u %u %c",&ch,&reps,&grade,&tail);
  if((fields==2||fields==3)&&ch>=37&&ch<=39&&reps>=1&&reps<=30&&grade<=4&&grade!=3){
    listen(ch,reps,grade);return;
  }
  if(sscanf(s,"SEND %u %u %c",&ch,&reps,&tail)==2&&(ch==0||(ch>=37&&ch<=39))&&reps>=1&&reps<=600){
    completed=sent=issued=cycles=peak=late=0;
    mode=ch;remaining=reps;
    if(!prepare()){end("ERR PREP");return;}
    Serial.printf_P(PSTR("OK READY ch=%u events=%u hz=%d,%d,%d\n"),ch,reps,offsets[0],offsets[1],offsets[2]);
    active=true;lastEvent=millis();interval=10;return;
  }
  Serial.println(F("ERR USE STATUS | DATA? | NAME WEMO8266 | SEND 0 20 | SCANADV 0 20 | DISCOVER 0 20 | LISTEN 38 5 | STOP"));
}
// Guard the final link as well as the IDE selections. The old script
// accomplished this with a custom linker rule outside the sketch.
static bool radioLayoutOK(){
  const auto inIRAM=[](uintptr_t a) { return a>=0x40100000u && a<0x4010c000u; };
  return inIRAM(uintptr_t(&push)) && inIRAM(uintptr_t(&scan::decode)) &&
         inIRAM(uintptr_t(&conn::decodeAligned)) && inIRAM(uintptr_t(&conn::decodeConnect)) &&
         inIRAM(uintptr_t(&conn::advCapture)) && inIRAM(uintptr_t(&conn::dataEvent)) &&
         uintptr_t(&ram)==0x3ffe8000u && uintptr_t(scan::response)>=0x3fff0000u;
}
static void begin(){
  system_set_os_print(0);
  wifi_set_opmode_current(NULL_MODE);
  Serial.begin(115200);Serial.setDebugOutput(false);delay(110);
  safe=ESP.getCpuFreqMHz()==160 && crcRom()==0x04d80e19 &&
      (!strncmp(system_get_sdk_version(),"3.0.5",5)||!strcmp(system_get_sdk_version(),"2.2.2-dev(38a443e)"))&&quiet();
  if(!radioLayoutOK()){
    safe=false;
    Serial.println(F("ERR WemoBLE radio memory layout. Check ESP8266 core 3.1.2 and MMU 16KB cache + 48KB IRAM (IRAM)."));
  }
  profiles::load();
  if(!v7::profile::validate(profiles::current()))safe=false;
  status();
}
static void poll(){
  static char line[96];static size_t len=0;static bool bad;
  while(Serial.available()){
    int c=Serial.read();
    if(c=='\n'){
      if(len&&!bad){line[len]=0;command(line);}
      len=0;bad=false;
    }else if(c!='\r'){
      if(c<32||c>126||len==sizeof(line)-1)bad=true;
      else if(!bad)line[len++]=char(c);
    }
  }
  if(active&&millis()-lastEvent>=interval){
    lastEvent=millis();interval=125+(os_random()%11);
    for(unsigned n=0;n<3;n++)if(!mode||mode==37+n){
      if(!burst(n)){Serial.printf_P(PSTR("FAIL channel=%u\n"),37+n);end("ERR RF");return;}
    }
    ++completed;
    if(!--remaining)end("OK DONE");
  }
  delay(1);
}
} // namespace wb

