// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "Common.h"
#include "Storage.h"
#if defined(ESP8266) && __has_include(<WemoPort.h>)
#include <WemoPort.h>
#endif
#if defined(ESP8266) && !defined(WB95_PROFILES)
#error "NimBLE Serial 9.5.3 requires NimBLE-ESP8266 0.4.0 or newer"
#endif
#include "Peripheral.h"
#ifndef WB90_CAPTURE
#define WB90_CAPTURE 0
#endif
#include "Central.h"

namespace bridge86 {
using v7::profile::Profile;
using v7::profile::active;
static Profile *incoming=nullptr;
static unsigned nextPart=0;
static uint32_t lastPart=0;
static bool sniffing=false;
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
#include "Analyzer.h"
static bool busy(){return sniffing||analyzer95::active()||server86::busy()||central86::busy();}
static void status(){
    char local[13]="-",direct[14]="-";
    char primary[13]="-",keyboard[13]="-",mouse[13]="-",pad[13]="-",uart[13]="-";
    if(ready86)formatAddress86(NimBLEDevice::getAddress(),local);
    if(ready86)server86::hid91::addresses(primary,keyboard,mouse,pad,uart);
    if(advDirected){
        direct[0]=advTarget.getType()?'R':'P';
        formatAddress86(advTarget,direct+1);
    }
    using namespace server86::hid91;
    sendLine<816>(PSTR("STATUS WemoBLE safe=%u rev=9.5.3 active=%u role=%s linked=%u central=1 activeScan=1 host=nimble portable=1 heap=%u save=1 broadcast=1 serverLive=1 blob=1 multi=1 longWrite=1 secondary=0 includes=0 security=1 mtuMax=64 dle=32 filter=1 privacy=0 cache=0 rssiCal=0 scanRepeat=1 sniff=%u advMs=%u direct=%s interval=%u timeout=%u window=%u scanInterval=%u boot=%u addr=%s r=%u w=%u notify=%u indicate=%u confirm=%u hid=%u hidMode=%s hidReady=%u leds=%u ids=%u gattAddr=%s keyAddr=%s mouseAddr=%s pairMode=%u keyBond=%u mouseBond=%u pairing=%u gamepad=%u uart=%u padAddr=%s uartAddr=%s padBond=%u uartBond=%u rf=%u padLive=%u padInterval=%u padSim=%u"),
        ready86,busy(),analyzer95::active()?"RF":sniffing?"SNIFF":central86::busy()?central86::role():server86::role(),linked(),unsigned(ESP.getFreeHeap()),unsigned(WB90_CAPTURE),
        advMs,direct,connInterval,connTimeout,scanWindow,scanInterval,bootAdv,local,
        server86::reads(),server86::writes(),server86::notifications(),server86::indications(),server86::confirmations(),
        server86::hid91::available(),server86::hid91::name(),server86::hid91::ready(),server86::hid91::leds.load(),
        separate,primary,keyboard,mouse,separate,bonded(Kind::Keyboard),bonded(Kind::Mouse),pairing(),
        available(),available(),pad,uart,bonded(Kind::Gamepad),bonded(Kind::Uart),unsigned(WB95_RF),available(),padInterval(),available());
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
    if(IS86("SEC"))security86::report(server86::mode==server86::Mode::Hid);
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
        if(unhex(s+5,bytes,6)==6 && !server86::hid91::reserved(NimBLEAddress(bytes,1)) &&
           security86::setAddress86(NimBLEAddress(bytes,1)))OUT("OK ADDR");
        else OUT("ERR ADDR");
    }else return false;
    return true;
}
#if WB90_CAPTURE
// The driver only queues received PDUs. UART formatting stays in loop().
static uint32_t captureStartUs, durationUs, forwarded;
static void finishCapture(const char *why){
    wb90_capture_stop();
    sniffing=false;
    OUT("CAPSTAT frames=%u dropped=%u reason=%s",unsigned(forwarded),unsigned(wb90_capture_drops()),why);
}
static void streamCapture(){
    if(!sniffing)return;
    if(!wb90_capture_active() || uint32_t(wb90_capture_micros()-captureStartUs)>=durationUs){
        finishCapture(wb90_capture_active()?"timeout":"radio");
        OUT("OK END");
        return;
    }
    wb90_frame_t f;
    if(!wb90_capture_read(&f))return;
    char body[85];
    hexBytes(f.data,f.len,body);
    OUT("PDU %u %u %u %u %u %s",unsigned(++forwarded),unsigned(f.us),unsigned(f.channel),
        unsigned(f.energy),unsigned(f.crc_ok),body);
}
static void startCapture(const char *args){
    unsigned ch,seconds,bad;
    if(!number(args,ch)||*args++!=' '||!pairOfNumbers(args,seconds,bad)||
       (ch!=0&&(ch<37||ch>39))||!seconds||seconds>300||bad>1){
        OUT("ERR SNIFF");return;
    }
    if(busy()||incoming){OUT("ERR BUSY");return;}
    captureStartUs=micros();
    if(!wb90_capture_start(ch,bad!=0)){OUT("ERR CAPTURE");return;}
    sniffing=true;
    durationUs=seconds*1000000u;
    forwarded=0;
    OUT("OK SNIFF ch=%u seconds=%u bad=%u us=%u",ch,seconds,bad,unsigned(captureStartUs));
}
#endif
static void command(char *s){
    if(IS86("STATUS")){status();return;}
    if(IS86("HOST")){host();return;}
    if(IS86("HELP")){
        OUT("NimBLE Serial 9.5.3 | STATUS HOST PROFILE BEGIN PART APPLY SAVE GET SET PHONEAUTO GATT DATA SEND SCANADV");
#if WB911_IDENTITIES
        OUT("HID PAIR KEYBOARD|MOUSE|GAMEPAD|UART (120s) | HID FORGET KEYBOARD|MOUSE|GAMEPAD|UART (idle only)");
#endif
        OUT("HID KEYBOARD|MOUSE | HID? | HID KEY modifiers usage | HID MOVE dx dy wheel | HID CLICK 1|2|4 | HID RELEASE");
        OUT("HID GAMEPAD | HID PAD buttons hat x y rx ry | HID UART | UART TX hex(1..20 bytes)");
        OUT("PAD <18 hex digits: seq, buttons LE, hat, X Y Rx Ry, XOR seeded A5> | PAD?");
        OUT("PAD FAST requests 15..20 ms once per gamepad link while controls are neutral");
        OUT("PAD SIM START | PAD SIM PING | PAD SIM STOP (gamepad only, 5500 ms timeout)");
#if WB95_RF
        OUT("RF seconds(3..300) | STOP");
#endif
        OUT("SCAN seconds [ACTIVE [address P|R]] [REPEAT]");
#if WB90_CAPTURE
        OUT("SNIFF 0|37|38|39 seconds(1..300) includeBadCRC(0|1)");
#endif
        OUT("SCAN CONNECT SERVICES CHARS DESCS READ READLONG BLOB MULTI WRITE WRITENR SUB PREPARE EXECUTE CANCEL STOP");
        OUT("SEC SECURE PASSKEY CONFIRM UNBOND FILTER MTUPREF DLE ADVMS DIRECT CONNPARAM SCANPARAM ADDR BOOT");
        return;
    }
    if(!ready86){OUT("ERR INIT");return;}
    if(analyzer95::active()){
        if(IS86("STOP"))analyzer95::stop();
        else OUT("ERR BUSY");
        return;
    }
    if(PREFIX86("RF ")){
        if(busy()||incoming)OUT("ERR BUSY");
        else analyzer95::start(s+3);
        return;
    }
#if WB90_CAPTURE
    if(sniffing){
        if(IS86("STOP")){finishCapture("stop");OUT("OK STOP");}
        else OUT("ERR BUSY");
        return;
    }
    if(PREFIX86("SNIFF ")){startCapture(s+6);return;}
#else
    if(PREFIX86("SNIFF ")){OUT("ERR UNSUPPORTED");return;}
#endif
    if(IS86("STOP")&&!busy()){cancelUpload();OUT("OK STOP");return;}
    if(security(s))return;
    if(IS86("HID?")){server86::hid91::state();return;}
    if(IS86("PAD?")){server86::hid91::pad951::stats();return;}
    if(PREFIX86("PAD SIM ")){server86::hid91::sim953::command(s+8);return;}
    if(PREFIX86("PAD ") && server86::hid91::sim953::active()){OUT("ERR PAD BUSY");return;}
    if(IS86("PAD FAST")){server86::hid91::pad951::fast();return;}
    if(PREFIX86("PAD ")){server86::hid91::pad951::command(s+4);return;}
    if(PREFIX86("UART TX ")){server86::hid91::uartTx(s+8);return;}
    if(PREFIX86("HID ")){
        if(incoming||central86::busy()||(server86::busy()&&server86::mode!=server86::Mode::Hid))OUT("ERR BUSY");
        else server86::hid91::command(s+4);
        return;
    }
    if(server86::mode==server86::Mode::Hid && (PREFIX86("GET ")||PREFIX86("SET "))){OUT("ERR BUSY");return;}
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
    server86::hid91::prepareIdentities();
    OUT("READY NimBLE Serial 9.5.3");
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
        // Avoid changing the radio clock halfway through a short command.
        if(!invalid && !Serial.available() && busy() && !linked()){
            const auto start=micros();
            while(!Serial.available() && uint32_t(micros()-start)<140u){}
        }
    }
#if WB90_CAPTURE
    streamCapture();
#endif
    analyzer95::poll();
}
} // namespace bridge86
