// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <Arduino.h>
#include <NimBLEDevice.h>
#include <atomic>
#include <stdarg.h>
#include <cstring>
#include "Profile.h"
#include "Factory.h"

#if defined(ESP8266)
namespace hidUart {
// During a link the ESP8266 can briefly change UART0's clock at each radio
// event. Send short bursts between scheduler calls and wait for the final
// stop bit before yielding. Keep callback messages out of a partial line.
static bool active, writing;
static char deferred[112];
static size_t used;
static void write(const uint8_t* p, size_t n) {
    if (writing) {
        // Only short pairing callbacks can run inside the yield below.
        if (n <= sizeof(deferred)-used) {
            memcpy(deferred+used,p,n);
            used+=n;
        }
        return;
    }
    writing=true;
    while (n || used) {
        const size_t count = n ? (n < 10 ? n : 10) : (used < 10 ? used : 10);
        Serial.write(n ? p : reinterpret_cast<const uint8_t*>(deferred),count);
        if (n) { p+=count; n-=count; }
        else { used-=count; memmove(deferred,deferred+count,used); }
        const uint32_t t=micros();
        while (Serial.availableForWrite() < UART_TX_FIFO_SIZE && uint32_t(micros()-t)<12000u) {}
        delayMicroseconds(96);
        if (n || used) optimistic_yield(0);
    }
    writing=false;
}
}
#endif
// One UART write per line on ESP32, including from the NimBLE host task.
template<size_t Capacity>
static void sendLine(const char* format, ...) {
    char text[Capacity];
    va_list args;
    va_start(args,format);
    const int n=vsnprintf_P(text,sizeof text,format,args);
    va_end(args);
    if(n<0 || size_t(n)>=sizeof text){Serial.println(F("ERR LINE"));return;}
    text[n]='\n';
#if defined(ESP8266)
    if (hidUart::active) {
        hidUart::write(reinterpret_cast<const uint8_t*>(text),size_t(n)+1);
        return;
    }
#endif
    Serial.write(reinterpret_cast<const uint8_t*>(text),size_t(n)+1);
}
#define OUT(fmt, ...) sendLine<272>(PSTR(fmt), ##__VA_ARGS__)
static void hexBytes(const uint8_t *bytes,size_t n,char *out){
    for(size_t i=0;i<n;++i){
        const auto hex=[](unsigned d){return char(d<10?'0'+d:'A'+d-10);};
        *out++=hex(bytes[i]>>4);
        *out++=hex(bytes[i]&15);
    }
    *out=0;
}
static int unhex(const char *src,uint8_t *bytes,size_t capacity){
    const size_t n=strlen(src);
    if(n%2 || n/2>capacity)return -1;
    for(size_t i=0;i<n;++i){
        char ch=src[i];
        if(ch>='a'&&ch<='f')ch-='a'-'A';
        int digit=ch>='0'&&ch<='9'?ch-'0':ch>='A'&&ch<='F'?ch-'A'+10:-1;
        if(digit<0)return -1;
        if(i&1)bytes[i/2]|=digit;
        else bytes[i/2]=digit<<4;
    }
    return int(n/2);
}
static void formatAddress86(const NimBLEAddress &addr,char *out){
    uint8_t b[6];
    for(unsigned i=0;i<6;++i)b[i]=addr.getVal()[5-i];
    hexBytes(b,6,out);
}
static bool parseAddress86(const char *arg,NimBLEAddress &addr){
    if(strlen(arg)!=14||arg[12]!=' '||(arg[13]!='0'&&arg[13]!='1'))return false;
    char mac[13]={};
    memcpy(mac,arg,12);
    uint8_t bytes[6];
    if(unhex(mac,bytes,6)!=6)return false;
    addr=NimBLEAddress(bytes,uint8_t(arg[13]-'0'));
    return !addr.isNull();
}
static uint8_t secMode=0;
static bool secRequire=false, secBond=false, secSC=false, secFilter=false;
static uint16_t advMs=100, connInterval=32, connTimeout=400, scanInterval=100, scanWindow=100;
static bool advDirected=false, bootAdv=false, customAddr=false;
static NimBLEAddress advTarget,filterTarget;
static uint16_t preferredMtu=64;
static bool ready86=false;
namespace security86 {
    static std::atomic<uint32_t> challenge{0};
    static void auth(NimBLEConnInfo &peer){
        challenge=0;
        if(peer.isEncrypted())
            OUT("SEC ENCRYPTED auth=%u bond=%u size=%u",peer.isAuthenticated(),peer.isBonded(),peer.getSecKeySize());
        else OUT("SEC FAILED 1");
    }
    static void input(NimBLEConnInfo &peer){
        challenge=0x10000u|peer.getConnHandle();
        OUT("SEC INPUT");
    }
    static void confirm(NimBLEConnInfo &peer,uint32_t number){
        challenge=0x20000u|peer.getConnHandle();
        OUT("SEC NUMBER %06u",unsigned(number));
    }
    static uint32_t display(){
        const uint32_t passkey=random(1000000L);
        OUT("SEC DISPLAY %06u",unsigned(passkey));
        return passkey;
    }
    static void configure(){
        static const uint8_t io[]={BLE_HS_IO_NO_INPUT_OUTPUT,BLE_HS_IO_DISPLAY_ONLY,
            BLE_HS_IO_KEYBOARD_ONLY,BLE_HS_IO_DISPLAY_YESNO,BLE_HS_IO_KEYBOARD_DISPLAY};
        NimBLEDevice::setSecurityIOCap(io[secMode]);
        NimBLEDevice::setSecurityAuth(secBond,secMode!=0,secSC);
    }
    static bool setFilter86(const NimBLEAddress &target,bool on){
        NimBLEAddress old=filterTarget;
        if(secFilter&&!NimBLEDevice::whiteListRemove(old))return false;
        if(on&&!NimBLEDevice::whiteListAdd(target)){
            secFilter=secFilter && NimBLEDevice::whiteListAdd(old);
            return false;
        }
        secFilter=on;
        filterTarget=on?target:NimBLEAddress();
        return true;
    }
    static bool setAddress86(const NimBLEAddress &addr){
        const auto *v=addr.getVal();
        if((v[5]&0xc0)!=0xc0)return false;
        const uint8_t all0[6]={0,0,0,0,0,0xc0},all1[6]={255,255,255,255,255,255};
        if(!memcmp(v,all0,6)||!memcmp(v,all1,6))return false;
        if(!NimBLEDevice::setOwnAddr(addr)||!NimBLEDevice::setOwnAddrType(BLE_OWN_ADDR_RANDOM))return false;
        return customAddr=true;
    }
    static void report(bool hid=false){
        char mac[13]="-";
        if(secFilter)formatAddress86(filterTarget,mac);
        OUT("OK SEC mode=%u bond=%u sc=%u saved=%u privacy=0 filter=%s type=%u mtu=%u require=%u",
            unsigned(secMode),hid||secBond,hid||secSC,NimBLEDevice::getNumBonds()>0,mac,
            secFilter?filterTarget.getType():0,preferredMtu,hid||secRequire);
    }
}
