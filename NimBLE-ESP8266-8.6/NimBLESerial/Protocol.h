// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "Common.h"
#include "Storage.h"
#include "Peripheral.h"
#include "Central.h"

namespace bridge86 {
using v7::profile::Profile;
using v7::profile::active;
static Profile *incoming=nullptr;
static unsigned nextPart=0;
static uint32_t lastPart=0;
static bool busy(){return server86::busy()||central86::busy();}
static bool linked(){return server86::connected()||central86::connected();}
static uint16_t handle(){return central86::connected()?central86::handle():server86::handle();}
static void cancelUpload(){delete incoming;incoming=nullptr;nextPart=0;}
static bool number(const char *&p,unsigned &n){
    n=0;
    if(*p<'0'||*p>'9')return false;
    while(*p>='0'&&*p<='9'){
        if(n>6553)return false;
        n=10*n+unsigned(*p++-'0');
    }
    return n<=65535;
}
static bool pairOfNumbers(const char *p,unsigned &a,unsigned &b){
    return number(p,a)&&*p++==' '&&number(p,b)&&!*p;
}
static bool singleNumber(const char *p,unsigned &value){return number(p,value)&&!*p;}
static void status(){
    char local[13]="-",direct[14]="-";
    if(ready86)formatAddress86(NimBLEDevice::getAddress(),local);
    if(advDirected){
        direct[0]=advTarget.getType()?'R':'P';
        formatAddress86(advTarget,direct+1);
    }
    sendLine<520>(PSTR("STATUS WemoBLE safe=%u rev=8.6 active=%u role=%s linked=%u central=1 activeScan=1 host=nimble portable=1 heap=%u save=1 broadcast=1 serverLive=1 blob=1 multi=1 longWrite=1 secondary=0 includes=0 security=1 mtuMax=64 dle=32 filter=1 privacy=0 cache=0 rssiCal=0 advMs=%u direct=%s interval=%u timeout=%u window=%u scanInterval=%u boot=%u addr=%s r=%u w=%u notify=%u indicate=%u confirm=%u"),
        ready86,busy(),central86::busy()?central86::role():server86::role(),linked(),unsigned(ESP.getFreeHeap()),
        advMs,direct,connInterval,connTimeout,scanWindow,scanInterval,bootAdv,local,
        server86::reads(),server86::writes(),server86::notifications(),server86::indications(),server86::confirmations());
}
static void host(){
    OUT("HOST NimBLE 2.6.1 ready=%u linked=%u heap=%u secondary=0 cache=0 security=1 mtuMax=64 filter=1 privacy=0 dle=32 rssiCal=0",
        ready86,linked(),unsigned(ESP.getFreeHeap()));
}
static void reg(const char *p,bool write){
    if(central86::busy()){OUT("ERR BUSY");return;}
    unsigned id;
    if(number(p,id))for(unsigned i=0;i<active.nc;++i){
        auto &c=active.items[i];
        if(c.id!=id)continue;
        if(write&&*p==' '){
            uint8_t bytes[20];
            const int n=unhex(p+1,bytes,sizeof bytes);
            if(n<1||!v7::profile::validValue(c,bytes,n))break;
            uint8_t old[20],len=c.len;
            memcpy(old,c.bytes,20);
            memset(c.bytes,0,20);memcpy(c.bytes,bytes,n);c.len=n;
            if((len!=n || memcmp(old,bytes,n)) && !server86::changed(id)){
                memcpy(c.bytes,old,20);c.len=len;
                break;
            }
        }else if(write||*p)break;
        char data[41];hexBytes(c.bytes,c.len,data);
        OUT("REG %u %s",id,data);return;
    }
    OUT("ERR REGISTER");
}
static void retrieve(){
    auto *src=reinterpret_cast<const uint8_t*>(&active);
    char part[65];
    for(unsigned i=0;i<33;++i){
        hexBytes(src+32*i,32,part);
        OUT("PART %u %s",i,part);
        yield();
    }
    OUT("OK PROFILE %08X",unsigned(profiles::checksum(active)));
}
static void uploadPart(const char *p){
    unsigned i=0;
    if(!incoming||!number(p,i)||i!=nextPart||i>=33||*p!=' '||
       unhex(p+1,reinterpret_cast<uint8_t*>(incoming)+32*i,32)!=32){
        cancelUpload();OUT("ERR PART");return;
    }
    ++nextPart;lastPart=millis();
    OUT("OK PART %u",i);
}
static void apply(const char *arg){
    uint8_t hash[4];
    if(!incoming||nextPart!=33||unhex(arg,hash,4)!=4||
       profiles::checksum(*incoming)!=((uint32_t(hash[0])<<24)|(uint32_t(hash[1])<<16)|(uint32_t(hash[2])<<8)|hash[3])||
       !v7::profile::validate(*incoming)){
        cancelUpload();OUT("ERR PROFILE");return;
    }
    if(!NimBLEDevice::setDeviceName(incoming->name)){
        cancelUpload();OUT("ERR NAME");return;
    }
    active=*incoming;cancelUpload();
    OUT("OK APPLY %08X",unsigned(profiles::checksum(active)));
}
static bool answer(uint32_t kind,unsigned value){
    if(!linked()||security86::challenge.load()!=(kind|handle()))return false;
    const uint16_t h=handle();
    auto *client=NimBLEDevice::getClientByHandle(h);
    auto *server=NimBLEDevice::getServer();
    if(!client&&!server)return false;
    auto peer=client?client->getConnInfo():server->getPeerInfoByHandle(h);
    if(peer.getConnHandle()!=h)return false;
    security86::challenge=0;
    return kind==0x10000?NimBLEDevice::injectPassKey(peer,value):NimBLEDevice::injectConfirmPasskey(peer,value==1);
}
#define IS86(token) (!strcmp_P(s,PSTR(token)))
#define PREFIX86(token) (!strncmp_P(s,PSTR(token),sizeof(token)-1))
static bool security(const char *s){
    unsigned a=0;
    if(IS86("SEC"))security86::report();
    else if(IS86("SECURE")){
        if(linked()&&NimBLEDevice::startSecurity(handle()))OUT("OK SECURE");
        else OUT("ERR SECURE");
    }else if(PREFIX86("PASSKEY ")){
        if(strlen(s+8)==6){
            unsigned pass=0;
            for(const char *p=s+8;*p;++p){
                if(*p<'0'||*p>'9'){OUT("ERR PASSKEY");return true;}
                pass=10*pass+(*p-'0');
            }
            if(answer(0x10000,pass)){OUT("OK PASSKEY");return true;}
        }
        OUT("ERR PASSKEY");
    }else if(PREFIX86("CONFIRM ")){
        if(singleNumber(s+8,a)&&a<=1&&answer(0x20000,a))OUT("OK CONFIRM");
        else OUT("ERR CONFIRM");
    }else return false;
    return true;
}
static bool configure(const char *s){
    unsigned a=0,b=0;
    if(PREFIX86("SEC ")){
        const size_t n=strlen(s);
        if((n==9||n==11)&&s[5]==' '&&s[7]==' '&&(n==9||s[9]==' ')&&s[4]>='0'&&s[4]<='4'&&
           s[6]>='0'&&s[6]<='1'&&s[8]>='0'&&s[8]<='1'&&(n==9||(s[10]>='0'&&s[10]<='1'))&&server86::discard()){
            secMode=s[4]-'0';secBond=s[6]=='1';secSC=s[8]=='1';
            if(n==11)secRequire=s[10]=='1';
            security86::configure();security86::report();
        }else OUT("ERR SEC");
    }else if(IS86("UNBOND")){
        if(NimBLEDevice::getNumBonds()==0||NimBLEDevice::deleteAllBonds())OUT("OK UNBOND");
        else OUT("ERR UNBOND");
    }else if(PREFIX86("FILTER ")){
        NimBLEAddress addr;bool off=IS86("FILTER OFF");
        if((off||parseAddress86(s+7,addr))&&security86::setFilter86(addr,!off))OUT("OK FILTER");
        else OUT("ERR FILTER");
    }else if(PREFIX86("MTUPREF ")){
        if(singleNumber(s+8,a)&&a>=23&&a<=64&&NimBLEDevice::setMTU(a)){preferredMtu=a;OUT("OK MTUPREF");}
        else OUT("ERR MTUPREF");
    }else if(PREFIX86("ADVMS ")){
        if(singleNumber(s+6,a)&&a>=20&&a<=10240){advMs=a;OUT("OK ADVMS");}
        else OUT("ERR ADVMS");
    }else if(PREFIX86("DIRECT ")){
        if(IS86("DIRECT OFF")){advDirected=false;OUT("OK DIRECT");}
        else {
            NimBLEAddress addr;
            if(parseAddress86(s+7,addr)){advTarget=addr;advDirected=true;OUT("OK DIRECT");}
            else OUT("ERR DIRECT");
        }
    }else if(PREFIX86("SCANPARAM ")){
        if(pairOfNumbers(s+10,a,b)&&storage86::validScan(a,b)){
            scanInterval=a;scanWindow=b;OUT("OK SCANPARAM");
        }else OUT("ERR SCANPARAM");
    }else if(PREFIX86("CONNPARAM ")){
        if(pairOfNumbers(s+10,a,b)&&storage86::validConn(a,b)){
            connInterval=a;connTimeout=b;OUT("OK CONNPARAM");
        }else OUT("ERR CONNPARAM");
    }else if(PREFIX86("BOOT ")){
        if(singleNumber(s+5,a)&&a<=1){bootAdv=a;OUT("OK BOOT");}
        else OUT("ERR BOOT");
    }else if(PREFIX86("ADDR ")){
        uint8_t bytes[6];
        if(unhex(s+5,bytes,6)==6&&security86::setAddress86(NimBLEAddress(bytes,1)))OUT("OK ADDR");
        else OUT("ERR ADDR");
    }else return false;
    return true;
}
static void command(char *s){
    if(IS86("STATUS")){status();return;}
    if(IS86("HOST")){host();return;}
    if(IS86("HELP")){
        OUT("NimBLE Serial 8.6 | STATUS HOST PROFILE BEGIN PART APPLY SAVE GET SET PHONEAUTO GATT DATA SEND SCANADV");
        OUT("SCAN CONNECT SERVICES CHARS DESCS READ READLONG BLOB MULTI WRITE WRITENR SUB PREPARE EXECUTE CANCEL STOP");
        OUT("SEC SECURE PASSKEY CONFIRM UNBOND FILTER MTUPREF DLE ADVMS DIRECT CONNPARAM SCANPARAM ADDR BOOT");
        return;
    }
    if(!ready86){OUT("ERR INIT");return;}
    if(IS86("STOP")&&!busy()){cancelUpload();OUT("OK STOP");return;}
    if(security(s))return;
    if(PREFIX86("GET ")||PREFIX86("SET ")){reg(s+4,*s=='S');return;}
    if(central86::busy()){
        if(IS86("DISC"))central86::stop();
        else if(!central86::command(s))OUT("ERR BUSY");
        return;
    }
    if(server86::busy()){
        if(!server86::command(s))OUT("ERR BUSY");
        return;
    }
    if(PREFIX86("PART ")){uploadPart(s+5);return;}
    if(PREFIX86("APPLY ")){apply(s+6);return;}
    cancelUpload();
    if(IS86("PROFILE")){retrieve();return;}
    if(IS86("BEGIN")){
        if(!server86::discard()||!(incoming=new(std::nothrow) Profile)){OUT("ERR MEMORY");return;}
        lastPart=millis();OUT("OK BEGIN");return;
    }
    if(IS86("SAVE")){
        if(server86::discard()&&storage86::save())OUT("OK SAVE");
        else OUT("ERR SAVE");
        return;
    }
    if(configure(s))return;
    if(PREFIX86("SCAN ")||PREFIX86("CONNECT ")){
        if(!server86::discard()){OUT("ERR BUSY");return;}
        central86::command(s);return;
    }
    if(!server86::command(s)&&!central86::command(s))OUT("ERR COMMAND");
}
#undef IS86
#undef PREFIX86
static void begin(){
    Serial.begin(115200);
    ready86=storage86::begin();
    if(!ready86){OUT("ERR INIT");return;}
    OUT("READY NimBLE Serial 8.6");
    if(bootAdv){
        char start[]="PHONEAUTO";
        server86::command(start);
    }
}
static void poll(){
    static char line[196];
    static unsigned len=0;
    static bool invalid=false;
    central86::poll();
    server86::poll();
    if(!linked())security86::challenge=0;
    if(incoming&&millis()-lastPart>30000u)cancelUpload();
    while(Serial.available()){
        int c=Serial.read();
        if(c<0)break;
        if(c=='\n'||c=='\r'){
            line[len]=0;
            if(invalid){cancelUpload();OUT("ERR LINE");}
            else if(len)command(line);
            memset(line,0,len);
            len=0;invalid=false;break;
        }
        if(c<32||c>126||len>=sizeof(line)-1)invalid=true;
        else if(!invalid)line[len++]=char(c);
        // At 115200 baud the next character arrives in about 87 us.
        // Avoid yielding to a scan halfway through a short UART command.
        if(!invalid && !Serial.available() && central86::busy() && !linked()){
            const auto start=micros();
            while(!Serial.available() && uint32_t(micros()-start)<140u){}
        }
    }
}
} // namespace bridge86
