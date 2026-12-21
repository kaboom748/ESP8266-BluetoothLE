// SPDX-License-Identifier: GPL-3.0-or-later
// Lab scannable advertising. Included inside namespace wb.
#pragma once
namespace scan {
constexpr unsigned N=7680, us=160, lead=142;
static Command response[maxPairs]; // stays outside the DMA bank
static unsigned rspCount;
static bool acceptAny;
static uint8_t mask[17];
struct Result {
 unsigned stage, start, aa, energy, txrx, lag, pll, dsp, total, firstPeak, prep;
 int slack;
 uint8_t data[17];
};
static bool IRAM_ATTR __attribute__((noinline)) sampleAt(unsigned at, Result& r){
 const unsigned conf=(N+1)|0x8000;
 wr(E20,conf);wr(E20,conf|ARM);
 unsigned when;
 while(int32_t((when=now())-at)<0){}
 wr(E20,conf|ARM|TR);wr(E20,conf|ARM);
 while(!(rd(E20)&FIN)){
   if(now()-when>41000){wr(E20,0);return false;}
 }
 unsigned report=rd(E24);wr(E20,conf);
 r.lag=when-at;
 return !(rd(E20)&ARM)&&report==(((N+1)<<16)|N);
}
// 40 Ms/s, IF +1 MHz, Q inverted. DC rejection by differencing samples
// spaced half a symbol apart. Cross product sign measures frequency error.
static inline __attribute__((always_inline)) int vote(const uint32_t* p){
 const unsigned a=p[0],b=p[20],c=p[40];
 int i=int32_t(b<<22)>>22, q=int32_t(b<<12)>>22;
 return (i-(int32_t(a<<22)>>22))*((int32_t(c<<12)>>22)-q)
       -(q-(int32_t(a<<12)>>22))*((int32_t(c<<22)>>22)-i);
}
static bool __attribute__((noinline,optimize("O2"))) IRAM_ATTR decode(Result& r){
 const uint32_t *raw=(const uint32_t*)ram.raw;
 unsigned best=0,matches=0; int quality=-2147483647;
 // Align on transition-rich access address. Never use CRC or payload for alignment.
 for(unsigned off=296;off<=392;off+=8){
   unsigned m=0;int score=0;
   const uint32_t* p=raw+off+8*40;
   for(unsigned k=0;k<12;++k,p+=40){
     int val=vote(p);int s=((0x8e89bed6u>>k)&1)?val:-val;
     m+=s>0;score+=s;
   }
   if(m>matches||(m==matches&&score>quality)){matches=m;best=off;quality=score;}
 }
 r.start=best;r.energy=quality;r.stage=1;
 if(matches<11)return false;
 const uint32_t* p=raw+best+8*40;
 uint32_t got=0;
 for(unsigned i=0;i<32;++i,p+=40)got|=unsigned(vote(p)>0)<<i;
 r.aa=got;r.stage=2;
 if(got!=0x8e89bed6u)return false;
 for(unsigned j=0;j<17;++j){
   unsigned octet=0;
   for(unsigned b=0;b<8;++b,p+=40)octet|=unsigned(vote(p)>0)<<b;
   r.data[j]=octet^mask[j];
 }
 uint8_t *d=r.data;
 r.stage=3;
 if((d[0]&0xbf)!=0x83||d[1]!=12)return false;
 r.stage=4;
 for(unsigned i=0;i<6;++i)if(d[i+8]!=BleWave::ADDRESS[i]||(!acceptAny&&d[i+2]!=peer[i]))return false;
 r.stage=5;
 unsigned crc=BleWave::detail::crc24(d,14);
 if((d[14]|(d[15]<<8)|(d[16]<<16))!=crc)return false;
 r.stage=6;return true;
}
// RX 1 MHz below, using the validated pair of synthesizer words measured
// by the SDK. Keep the VCO on the current coarse range for this small hop.
static uint32_t rxWord[3];
static inline void IRAM_ATTR hop(unsigned word){
  uint8_t tuple[4]={uint8_t(word>>16),uint8_t(word>>8),uint8_t(word),0};
  ((void (*)(uint8_t*))g_phyFuns[56])(tuple);
}
static bool IRAM_ATTR finishHop(unsigned at,unsigned expected){
  while(now()-at<3200u){}
  return lock()&&sdm()==expected&&!ioBad;
}
struct Radio {
 uint32_t mac,rx,pc,e20,e4c;
 unsigned bg[5], x,y,g,h;
 uint8_t v,w,z;
 static constexpr unsigned ids[5]={2,7,1,6,0};
 unsigned values[5];
 void IRAM_ATTR open(){
   for(int j=0;j<5;j++)values[j]=pathData[sdkPath][j];
   mac=rd(MAC);rx=rd(RX);pc=rd(PC);e20=rd(E20);e4c=rd(E4C);
   wr(MAC,0);wr(RX,rx|(1u<<27));wr(PC,pc|1);
   x=pbget(0,2);y=pbget(1,2);g=pbget(3,1);h=pbget(3,2);
   v=ir(119,0,9);w=ir(119,0,28);z=ir(124,1,21);
   for(int j=0;j<5;++j)bg[j]=pbget(ids[j],1);
   wr(E4C,0x03020100);
 }
 bool IRAM_ATTR tx(){
   iw(119,0,9,txScale);iw(119,0,28,w|64);iw(124,1,21,z|1);
   if(ioBad||!pbput(3,1,g)||!pbput(3,2,h))return false;
   for(int j=0;j<5;++j)if(!pbput(ids[j],1,values[j]))return false;
   return pbput(0,2,cx)&&pbput(1,2,cy);
 }
 bool IRAM_ATTR receive(){
   bool ok=pbput(2,1,0x1c6);
   for(int j=4;j>0;--j)ok=pbput(ids[j],1,bg[j])&&ok;
   iw(119,0,9,v);iw(119,0,28,w);iw(124,1,21,z);
   return ok&&!ioBad&&pbput(0,2,x)&&pbput(1,2,y)&&pbput(3,1,0x60)&&pbput(3,2,30);
 }
 bool IRAM_ATTR close(){
   wr(E20,e20&~(ARM|TR|FIN));wr(E4C,e4c);
   bool ok=pbput(2,1,bg[0]);
   for(int j=4;j>0;--j)ok=pbput(ids[j],1,bg[j])&&ok;
   ok=pbput(3,1,g)&&ok;ok=pbput(3,2,h)&&ok;
   ok=pbput(0,2,x)&&ok;ok=pbput(1,2,y)&&ok;
   iw(119,0,9,v);iw(119,0,28,w);iw(124,1,21,z);
   for(int j=0;j<5;++j)ok=ok&&pbget(ids[j],1)==bg[j];
   ok=ok&&pbget(0,2)==x&&pbget(1,2)==y&&pbget(3,1)==g&&pbget(3,2)==h&&
       ir(119,0,9)==v&&ir(119,0,28)==w&&ir(124,1,21)==z&&!ioBad;
   wr(RX,rx);wr(PC,pc&~2u);wr(MAC,mac);
   return ok&&quiet()&&rd(E4C)==e4c&&ram.raw[WORDS]==0x16487531;
 }
};
static bool make(unsigned n){
 // Keep the flags in the primary advertisement. Return the other AD fields
 // only after an addressed, CRC-verified scan request.
 unsigned skip=adLen>=3&&ad[0]==2&&ad[1]==1?3:0;
 const uint8_t primary[3]={2,1,skip?ad[2]:uint8_t(4)};
 count=BleWave::generate(37+n,rate,offsets[n],skew,radius,
   [](unsigned j,int i,int q){ram.seq[0][j]={uint32_t((int(cx)+i)<<5),uint32_t(((int(cy)-q)<<5)|4)};},primary,3,0x46);
 rspCount=BleWave::generate(37+n,rate,offsets[n],skew,radius,
   [](unsigned j,int i,int q){response[j]={uint32_t((int(cx)+i)<<5),uint32_t(((int(cy)-q)<<5)|4)};},ad+skip,adLen-skip,0x44);
 memset(mask,0,17);BleWave::detail::whiten(mask,17,37+n);
 ram.raw[WORDS]=0x16487531;
 return count==304&&rspCount==16*(16+adLen-skip);
}
static bool IRAM_ATTR __attribute__((noinline)) once(unsigned n,Result& r,bool prepared=false){
 if(!prepared&&(!make(n)||!tune(n,false)))return false;
 unsigned flags=xt_rsil(15);
 Radio radio;
 radio.open();
 bool good=!ioBad&&radio.tx()&&pbget(2,1)==radio.values[0]&&pbget(7,1)==radio.values[1]&&pbget(0,2)==cx&&pbget(1,2)==cy&&push(ram.seq[0]);
 if(good){
   ++sent;r.firstPeak=peak;
   const unsigned finish=packetEnd;
   good=radio.receive();
   hop(rxWord[n]);unsigned begin=now();r.txrx=begin-finish;
   good=finishHop(begin,rxWord[n])&&good&&sampleAt(finish+lead*us,r);
   unsigned t=now();
   hop(cfg[n]);r.pll=now()-t;
   unsigned a=now();
   const bool request=good&&r.lag<160&&decode(r);
   r.dsp=now()-a;
   good=finishHop(a,cfg[n])&&good;
   if(good&&request){
     // From the observed request, not a stored copy. The coarse symbol
     // estimate includes about 0.4 us of receive path delay on E20.
     const unsigned due=finish+(lead+176+150)*us+r.lag+4*(r.start-16u);
     unsigned pre=now();
     if(int32_t(due-now())>2750){
       good=radio.tx();r.prep=now()-pre;
       count=rspCount;r.slack=int32_t(due-now());
       if(good&&r.slack>320){
         good=push(response,due,true);
         if(good){r.stage=7;++sent;}
       }
     }else r.slack=int32_t(due-now());
   }
   r.total=now()-finish;
 }
 if(!radio.close())safe=false;
 xt_wsr_ps(flags);
 return good&&safe&&sdm()==cfg[n]&&!ioBad;
}
}
static void exchange(unsigned ch,unsigned reps,bool open){
 using namespace scan;
 if(!canCapture()||uint32_t(response)<0x3fff0000u){Serial.println(F("ERR BANK"));return;}
 acceptAny=open;
 if(strcmp(system_get_sdk_version(),"2.2.2-dev(38a443e)")){Serial.println(F("ERR SDK"));return;}
 mode=ch;completed=sent=issued=cycles=late=peak=0;
 if(!prepare()||!nominal()){end("ERR PREP");return;}
 for(unsigned n=0;n<3;++n)if(!mode||mode==37+n){
   unsigned old=cfg[n];int hz=offsets[n];
   if(!tune(n,true,true)){end("ERR RXLO");return;}
   rxWord[n]=cfg[n];cfg[n]=old;offsets[n]=hz;
   if(!tune(n,false)){end("ERR TXLO");return;}
 }
 Serial.printf_P(PSTR("OK SCANADV ch=%u events=%u filter=%s\n"),ch,reps,open?"ANY":"PEER");
 unsigned req=0,rsp=0;
 for(;completed<reps;++completed){
   const unsigned when=millis();
   Result events[3]{};
   for(unsigned n=0;n<3;++n)if(!mode||mode==37+n){
     if(!once(n,events[n])){end("ERR SCANRF");return;}
   }
   // Keep logging out of the inter-channel interval.
   for(unsigned n=0;n<3;++n)if(!mode||mode==37+n){
     const Result& r=events[n];
     req+=r.stage>=6;rsp+=r.stage==7;
     Serial.printf_P(PSTR("EV %u ch=%u stage=%u start=%u aa=%08x e=%d txrx=%u lag=%u pll=%u dsp=%u prep=%u slack=%d total=%u peak=%u/%u"),completed,n+37,r.stage,r.start,r.aa,int(r.energy),r.txrx,r.lag,r.pll,r.dsp,r.prep,r.slack,r.total,r.firstPeak,peak);
     if(!open&&r.stage>=6){Serial.print(F(" pdu="));for(auto b:r.data)Serial.printf_P(PSTR("%02X"),b);}
     Serial.println();

   }
   if(completed+1==reps)continue;
   unsigned period=125+os_random()%11;
   while(millis()-when<period){
     if(Serial.available()){while(Serial.available())Serial.read();end("OK STOP");return;}
     delay(1);
   }
 }
 Serial.printf_P(PSTR("SCAN requests=%u responses=%u\n"),req,rsp);end("OK DONE");
}

