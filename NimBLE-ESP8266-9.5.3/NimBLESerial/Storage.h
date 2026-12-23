// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <EEPROM.h>

// Retain the version 7 profile prefix. The radio, identity and key records
// owned by WemoSolo and NimBLE are never interpreted or edited by this sketch.
namespace storage86 {
constexpr size_t sector=4096, offset=1536;
constexpr uint32_t magic=0x36424d57, settingsMagic=0x31533638;
struct Settings {
    uint32_t tag,checksum;
    uint16_t interval,timeout,scan,window,advertise,mtu;
    uint8_t mode,flags,own[6],direct[7],filter[7];
};
static_assert(sizeof(Settings)+offset<=sector,"Storage layout");
static uint32_t digest(const Settings &s){
    const auto *bytes=reinterpret_cast<const uint8_t*>(&s);
    uint32_t h=2166136261u;
    for(unsigned i=8;i<sizeof s;++i)h=(h^bytes[i])*16777619u;
    return h;
}
static bool validConn(unsigned i,unsigned t){return i>=6&&i<=3200&&t>=10&&t<=3200&&4*t>i;}
static bool validScan(unsigned i,unsigned w){return i>=3&&i<=10240&&w>=3&&w<=i;}
static void storeAddr(uint8_t *bytes,const NimBLEAddress &a){
    for(unsigned i=0;i<6;++i)bytes[i]=a.getVal()[5-i];
}
static bool open(){
    // EEPROM allocates a whole sector, which needs a contiguous block.
    void *block=malloc(sector);
    if(!block)return false;
    free(block);
    EEPROM.begin(sector);
    return EEPROM.length()==sector;
}
static bool begin(){
    using namespace v7::profile;
    Settings s{};
    bool profileOK=false;
    if(open()){
        uint32_t tag=0,hash=0;
        EEPROM.get(0,tag);
        if(tag==magic){
            EEPROM.get(4,hash);EEPROM.get(8,active);
            profileOK=profiles::checksum(active)==hash&&validate(active);
            if(profileOK)EEPROM.get(offset,s);
        }
        EEPROM.end();
    }
    if(!profileOK)memcpy_P(&active,&profiles::factory,sizeof active);
    if(!validate(active)||!NimBLEDevice::init(active.name))return false;
    if(s.tag==settingsMagic && s.checksum==digest(s) && s.mode<5 && s.mtu>=23 && s.mtu<=64 &&
       validConn(s.interval,s.timeout) && validScan(s.scan,s.window) && s.advertise>=20&&s.advertise<=10240 &&
       s.direct[6]<2&&s.filter[6]<2){
        secMode=s.mode;secBond=s.flags&1;secSC=s.flags&2;secRequire=s.flags&4;
        advDirected=s.flags&8;bootAdv=s.flags&16;
        connInterval=s.interval;connTimeout=s.timeout;scanInterval=s.scan;scanWindow=s.window;
        advMs=s.advertise;preferredMtu=s.mtu;
        if(advDirected)advTarget=NimBLEAddress(s.direct,s.direct[6]);
        if((s.flags&32)&&!security86::setAddress86(NimBLEAddress(s.own,1)))return false;
        if((s.flags&64)&&!security86::setFilter86(NimBLEAddress(s.filter,s.filter[6]),true))return false;
    }
    security86::configure();
    return NimBLEDevice::setMTU(preferredMtu);
}
static bool save(){
    using namespace v7::profile;
    if(!validate(active)||ESP.getFreeHeap()<4800||!open())return false;
    uint32_t tag=0;
    EEPROM.get(0,tag);
    if(tag!=magic){
        for(size_t i=0;i<sector;++i)if(EEPROM.read(i)!=0xff){EEPROM.end();return false;}
    }
    Settings s{};
    s.tag=settingsMagic;
    s.interval=connInterval;s.timeout=connTimeout;s.scan=scanInterval;s.window=scanWindow;
    s.advertise=advMs;s.mtu=preferredMtu;s.mode=secMode;
    s.flags=secBond|(secSC<<1)|(secRequire<<2)|(advDirected<<3)|(bootAdv<<4)|(customAddr<<5)|(secFilter<<6);
    if(customAddr)storeAddr(s.own,NimBLEDevice::getAddress());
    if(advDirected){storeAddr(s.direct,advTarget);s.direct[6]=advTarget.getType();}
    if(secFilter){storeAddr(s.filter,filterTarget);s.filter[6]=filterTarget.getType();}
    s.checksum=digest(s);
    const auto check=profiles::checksum(active);
    EEPROM.put(0,magic);EEPROM.put(4,check);EEPROM.put(8,active);EEPROM.put(offset,s);
    const bool ok=EEPROM.commit();
    EEPROM.end();
    return ok;
}
}
