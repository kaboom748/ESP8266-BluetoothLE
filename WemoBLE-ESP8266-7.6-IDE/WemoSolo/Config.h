// SPDX-License-Identifier: GPL-3.0-or-later
// Included inside wb. No heap allocation and no runtime writes to flash
// during advertising or an established link.
#pragma once
namespace profiles {
using v7::profile::Profile;
using v7::profile::Item;
using v7::profile::shortId;
static const Profile factory PROGMEM = {
 1,4,7,"WEMO8266",{
  {{0x0a,0x18},"Device Information"},
  {{0x0f,0x18},"Battery Service"},
  {{0x1a,0x18},"Environmental Sensing"},
  {{0x01,0xd6,0x2c,0x05,0x83,0xdc,0xe9,0x91,0x54,0x4a,0xaf,0x35,0x01,0x00,0x56,0x82},"Data Exchange"}
 },{
  {{0x29,0x2a},0,1,2,6,15,"WemoBLE Project","Manufacturer",""},
  {{0x24,0x2a},0,2,2,6,7,"D1 mini","Model Number",""},
  {{0x26,0x2a},0,3,2,6,3,"7.6","Firmware Revision",""},
  {{0x19,0x2a},1,4,18,2,1,{100},"Battery Level","%"},
  {{0x6e,0x2a},2,5,18,8,2,{0xca,8},"Temperature","\xc2\xb0" "C"},
  {{0x6f,0x2a},2,6,18,9,2,{0x94,0x11},"Humidity","%"},
  {{0x01,0xd6,0x2c,0x05,0x83,0xdc,0xe9,0x91,0x54,0x4a,0xaf,0x35,0x02,0x00,0x56,0x82},
   3,7,62,6,8,"WEMO8266","Message",""}
 }
};
static Profile& current(){return v7::profile::active;}
static uint32_t checksum(const Profile& p){
 const auto *b=reinterpret_cast<const uint8_t*>(&p);
 uint32_t h=2166136261u;
 for(unsigned i=0;i<sizeof(p);++i)h=(h^b[i])*16777619u;
 return h;
}
constexpr uint32_t tag=0x36424d57;
struct Image { uint32_t magic, check; Profile content; };
static_assert(sizeof(Image)==1064,"flash record");
static unsigned indexNext=99;
// The lower 32 KiB are already reserved for the hardware's E20 capture.
// Reuse the first 1064 bytes only when the radio is idle.
static Image &staging(){return *reinterpret_cast<Image*>(&ram);}
static uint32_t address(){return uint32_t(&_EEPROM_start)-0x40200000u;}
static bool readImage(){
 auto &a=staging();
 return ESP.flashRead(address(),reinterpret_cast<uint32_t*>(&a),sizeof(a));
}
static bool valid(const Image& a){
 return a.magic==tag&&a.check==checksum(a.content)&&v7::profile::validate(a.content);
}
static void load(){
 auto &a=staging();
 if(readImage()&&valid(a))current()=a.content;
 else memcpy_P(&current(),&factory,sizeof(Profile));
}
static bool persist(){
 if(!safe||active||!quiet()||!v7::profile::validate(current()))return false;
 auto &a=staging();
 if(!readImage())return false;
 if(valid(a)&&!memcmp(&a.content,&current(),sizeof(Profile)))return true;
 // Refuse to erase an EEPROM sector belonging to another application.
 if(a.magic!=tag){
  if(!ESP.flashRead(address(),reinterpret_cast<uint32_t*>(&ram),4096))return false;
  for(unsigned i=0;i<1024;++i)if(ram.raw[i]!=0xffffffffu)return false;
 }
 a.magic=tag;a.content=current();a.check=checksum(current());
 if(!ESP.flashEraseSector(address()/4096)||
    !ESP.flashWrite(address(),reinterpret_cast<uint32_t*>(&a),sizeof(a)))return false;
 return readImage()&&valid(a)&&!memcmp(&current(),&a.content,sizeof(Profile));
}
static void hexline(const uint8_t* b,unsigned n){
 char buf[66];
 for(unsigned i=0;i<2*n;++i){
  unsigned a=(b[i/2]>>(i%2?0:4))&15u;
  buf[i]=char(a+(a<10?'0':'A'-10));
 }
 buf[2*n]='\n'; Serial.write(reinterpret_cast<const uint8_t*>(buf),2*n+1);
}
static void report(unsigned i,bool changed=false){
 auto &c=current().items[i];
 if(changed)Serial.printf_P(PSTR("CHANGED %u "),c.id);
 else Serial.printf_P(PSTR("REG %u "),c.id);
 hexline(c.bytes,c.len);
}
template<class DB> static bool reg(const char* s,DB& db,bool linked){
 bool write=!strncmp(s,"SET ",4);
 if(!write&&strncmp(s,"GET ",4))return false;
 const char *arg=s+4; unsigned id=0;
 while(*arg>='0'&&*arg<='9'&&id<100)id=10*id+(*arg++-'0');
 for(unsigned i=0;i<current().nc;++i){
  auto &c=current().items[i];if(c.id!=id)continue;
  if(write&&*arg==' '){
   ++arg;unsigned len=strlen(arg)/2;uint8_t bytes[20];
   if(len>20||!fromHex(arg,bytes,len)||!db.set(i,bytes,len))break;
   if(!linked)db.pending=0;
  }else if(write||*arg)break;
  report(i);return true;
 }
 Serial.println(F("ERR REGISTER"));return true;
}
static bool command(const char *s){
 constexpr unsigned chunk=32,total=sizeof(Profile)/chunk;
 static_assert(total==33,"host chunk count");
 auto &tmp=staging().content;
 if(!strcmp(s,"BEGIN")){indexNext=0;Serial.println(F("OK BEGIN"));return true;}
 if(!strncmp(s,"PART ",5)){
  unsigned i=0;const char *arg=s+5;
  while(*arg>='0'&&*arg<='9'&&i<100)i=10*i+(*arg++-'0');
  if(i!=indexNext||i>=total||*arg!=' '||!fromHex(arg+1,reinterpret_cast<uint8_t*>(&tmp)+i*chunk,chunk)){
   indexNext=99;Serial.println(F("ERR PART"));return true;
  }
  ++indexNext;Serial.printf_P(PSTR("OK PART %u\n"),i);return true;
 }
 if(!strncmp(s,"APPLY ",6)){
  uint8_t b[4];
  bool complete=indexNext==total&&fromHex(s+6,b,4);indexNext=99;
  if(!complete||checksum(tmp)!=(uint32_t(b[0])<<24|uint32_t(b[1])<<16|uint32_t(b[2])<<8|b[3])||
     !v7::profile::validate(tmp)){
   Serial.println(F("ERR PROFILE"));return true;
  }
  current()=tmp;
  Serial.printf_P(PSTR("OK APPLY %08X\n"),checksum(current()));return true;
 }
 indexNext=99;
 if(!strcmp(s,"PROFILE")){
  const auto *src=reinterpret_cast<const uint8_t*>(&current());
  for(unsigned i=0;i<total;++i){
   Serial.printf_P(PSTR("PART %u "),i);hexline(src+i*chunk,chunk);yield();
  }
  Serial.printf_P(PSTR("OK PROFILE %08X\n"),checksum(current()));return true;
 }
 if(!strcmp(s,"SAVE")){
  if(persist())Serial.println(F("OK SAVE"));else Serial.println(F("ERR SAVE"));
  return true;
 }
 return false;
}
// Announce the complete list of assigned services. If there are only custom
// services, list the first 128-bit UUID and flag whether the list is partial.
static unsigned advertising(uint8_t *a){
 const auto &p=current();unsigned n=strlen(p.name);
 a[0]=2;a[1]=1;a[2]=6;a[3]=n+1;a[4]=9;memcpy(a+5,p.name,n);
 unsigned len=n+5,w=0;
 for(unsigned k=0;k<p.ns;++k){
  const auto *u=p.services[k].uuid;
  if(shortId(u)){memcpy(a+len+2+w,u,2);w+=2;}
 }
 if(w){a[len]=w+1;a[len+1]=3;return len+2+w;}
 a[len]=17;a[len+1]=p.ns==1?7:6;
 memcpy(a+len+2,p.services[0].uuid,16);return len+18;
}
} // namespace profiles
