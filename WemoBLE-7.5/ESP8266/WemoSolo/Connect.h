// SPDX-License-Identifier: GPL-3.0-or-later
// Experimental legacy LE 1M peripheral, filtered GATT or explicitly open PHONE mode.
// Included inside wb. No driver call or heap access during E20 acquisition.
#pragma once
#include "Receive.h"
#include "Rearm.h"
namespace conn {
constexpr unsigned us=160;
static v7::Link link;
static bool phone,stopped,fullWindow,termSent;
static unsigned aaHint;
static v72::Schedule pending;
static unsigned airChannel;

struct Params {
 uint32_t aa,crc,win,offset,period,timeout,hop,latency,ppm;
 uint8_t map[5],used[37];
 unsigned n;
} static par;
static uint8_t mask[40];
static uint32_t lut[256];
static unsigned words[4];
static uint16_t *wave(unsigned i){return reinterpret_cast<uint16_t*>(scan::response)+i*592;}
struct Frame {
 unsigned phase,match,start,samples,gate,energy,rest,decodeTicks,delay,at,header;
 unsigned trial,guard,floorAtPeak,peakTime,dc;
 int slack;unsigned cut;
 uint8_t data[40];
};
static uint32_t le(const uint8_t *p,unsigned n){
 unsigned x=0;while(n)x=(x<<8)|p[--n];return x;
}
static uint32_t crc24(const uint8_t *d,unsigned len,uint32_t crc){
 for(unsigned i=0;i<len;++i)crc=(crc>>8)^lut[uint8_t(d[i]^crc)];
 return crc;
}
static uint8_t reverseOct[256];
static void initcrc(){
 for(unsigned i=0;i<256;++i){
  unsigned k=0;for(unsigned j=0;j<8;++j)k=(k<<1)|((i>>j)&1);reverseOct[i]=k;
  unsigned a=i;for(unsigned j=0;j<8;++j)a=(a>>1)^((a&1)?0xda6000u:0);
  lut[i]=a;
 }
}
static void whiten(unsigned ch){
 memset(mask,0,sizeof(mask));BleWave::detail::whiten(mask,sizeof(mask),ch);
}
static void mapChannels(const uint8_t *m){
 par.n=0;
 memcpy(par.map,m,5);par.map[4]&=31;
 for(unsigned i=0;i<37;++i)if(par.map[i/8]&(1u<<(i%8)))par.used[par.n++]=i;
}
static bool params(const uint8_t *d){
 // RxAdd must be random (the Wemos). Accept either InitA type only in PHONE.
 if((d[0]&0x8f)!=0x85||d[1]!=34||memcmp(d+8,BleWave::ADDRESS,6))return false;
 if(!phone&&(!(d[0]&0x40)||memcmp(d+2,peer,6)))return false;
 par={};par.aa=le(d+14,4);
 unsigned c=le(d+18,3);
 for(unsigned i=0;i<24;++i)par.crc=(par.crc<<1)|((c>>i)&1);
 par.win=d[21];par.offset=le(d+22,2);par.period=le(d+24,2);par.timeout=le(d+28,2);par.hop=d[35]&31;par.ppm=timing74::scaPpm(d[35]>>5);
 par.latency=le(d+26,2);
 if(!v72::validMap(d+30))return false;
 mapChannels(d+30);
 return par.aa!=0x8e89bed6u&&par.hop>=5&&par.hop<=16&&
   v72::validTiming(par.win,par.offset,par.period,par.latency,par.timeout);
}
static unsigned channel(unsigned ev){
 unsigned j=((ev+1)*par.hop)%37;
 return par.map[j/8]&(1u<<(j%8))?j:par.used[j%par.n];
}
static bool synth(unsigned mhz,unsigned& word,int& hz){
 unsigned base=mhz<=2412?2412:mhz>=2472?2472:2412+5*((mhz-2410)/5);
 set_rf_freq_offset(1,base,(int(mhz)-int(base))*1024);
 delayMicroseconds(55);
 if(!lock()||!quiet())return false;
 word=sdm();
 int64_t err=int64_t(mhz)*1000000*262144-int64_t(word+2097152)*78000000;
 hz=int((err+(err<0?-131072:131072))/262144);
 return !ioBad&&abs(hz)<1800;
}
// Two I/Q samples per bit. Accumulated phase advances by a quarter
// turn. Only the preceding/current/following signs affect edge smoothing.
// Precompute these local corrections once, keeping the original rounding.
static int8_t sineTable[1024];
static uint32_t deltaI[8][2],deltaQ[8][2];
static void initWave(){
 for(unsigned i=0;i<1024;++i)sineTable[i]=BleWave::detail::sine(i<<22,radius);
 for(unsigned j=0;j<8;++j){
  uint8_t triplet=uint8_t(j);
  BleWave::detail::Cursor ci{},cq{};
  const uint32_t prior=(j&1)?0x40000000u:0xc0000000u;
  for(unsigned k=0;k<2;++k){
   int t=1250+500*k;
   deltaI[j][k]=ci.phase(&triplet,t,3)-prior+0x40000000u;
   deltaQ[j][k]=cq.phase(&triplet,t+skew,3)-prior;
  }
 }
}
// Precompute all four sequence-number cases. Pack two unsigned 7-bit
// amplitudes into one word so all waveforms fit in the upper DMA-safe bank.
static __attribute__((noinline,optimize("O3"))) void prepareData(unsigned ch,int hz){
 whiten(ch);
 for(unsigned j=0;j<4;++j){
   link.preview(j);
   unsigned n=link.txLen;
   uint8_t b[37]={uint8_t((par.aa&1)?0x55:0xaa)};
   memcpy(b+1,&par.aa,4);memcpy(b+5,link.tx,n);
   unsigned c=crc24(link.tx,n,par.crc);memcpy(b+5+n,&c,3);
   for(unsigned i=0;i<n+3;++i)b[i+5]^=mask[i];
   unsigned bits=(8+n)*8;
   int64_t delta=int64_t(hz)*4294967296LL;
   uint32_t step=delta/rate,shift=delta*skew/1000000000LL;
   uint16_t *p=wave(j);
   words[j]=bits*2;
   uint32_t carrier=1u<<21;
   unsigned prev=b[0]&1;
   for(unsigned bit=0;bit<bits;++bit){
     unsigned value=(b[bit/8]>>(bit&7))&1u;
     unsigned next=bit+1<bits?((b[(bit+1)/8]>>((bit+1)&7))&1u):value;
     unsigned pattern=prev|(value<<1)|(next<<2);
     for(unsigned k=0;k<2;++k){
       int x=int(cx)+sineTable[(carrier+deltaI[pattern][k])>>22];
       int y=int(cy)-sineTable[(carrier+deltaQ[pattern][k]+shift)>>22];
       *p++=uint16_t(x|(y<<8));carrier+=step;
     }
     prev=value;
     carrier+=value?0x40000000u:0xc0000000u;
   }
 }
}
static bool IRAM_ATTR __attribute__((noinline,optimize("O2"))) send(unsigned j,unsigned due){
 const uint16_t* p=wave(j);
 const uint32_t lane=(rd(PC)&0xffff0001u)|(2u<<14);
 unsigned n=words[j],t=due;
 for(unsigned k=0;k<n;++k){
  unsigned s=p[k],x=lane|((s&127u)<<5),y=lane|((s>>8)<<5)|4u,z;
  while(int32_t((z=now())-t)<0){}
  if(z-t>=slot)return false;
  wr(PC,x|2);wr(PC,x);wr(PC,y|2);wr(PC,y);t+=slot;
 }
 while(int32_t(now()-t)<0){}
 uint32_t x=lane|(cx<<5),y=lane|(cy<<5)|4;
 wr(PC,x|2);wr(PC,x);wr(PC,y|2);wr(PC,y);
 return true;
}
template<unsigned fs>static inline __attribute__((always_inline)) int vote(const uint32_t* p){
 unsigned a=p[0],b=p[fs/2],c=p[fs];
 int i=int32_t(b<<22)>>22,q=int32_t(b<<12)>>22;
 return (i-(int32_t(a<<22)>>22))*((int32_t(c<<12)>>22)-q)
       -(q-(int32_t(a<<12)>>22))*((int32_t(c<<22)>>22)-i);
}
// Byte-wide discriminator for the 20 MS/s case. Share each end point
// with the next symbol. Evaluate the same cross product as vote<20>,
// avoiding spills and branches in the finite response window.
static inline __attribute__((always_inline)) unsigned oct20(const uint32_t* p){
 unsigned x,i,q,j,r,u,v,t,w;
 #define WB_DBIT20(b) \
 "l32i %[u],%[p],(" #b "*80+40)\n" \
 "l32i %[v],%[p],(" #b "*80+80)\n" \
 "slli %[j],%[u],22\nslli %[r],%[u],12\n" \
 "srai %[j],%[j],22\nsrai %[r],%[r],22\n" \
 "sub %[t],%[j],%[i]\nsub %[w],%[r],%[q]\n" \
 "slli %[i],%[v],22\nslli %[q],%[v],12\n" \
 "srai %[i],%[i],22\nsrai %[q],%[q],22\n" \
 "sub %[j],%[i],%[j]\nsub %[r],%[q],%[r]\n" \
 "mull %[w],%[w],%[j]\nmull %[t],%[t],%[r]\n" \
 "sub %[u],%[w],%[t]\n" \
 "extui %[u],%[u],31,1\n" \
 "addx2 %[x],%[x],%[u]\n"
 // Accumulate least significant bit first, then reverse with a byte table.
 asm volatile(
 "l32i %[v],%[p],0\nmovi %[x],0\n"
 "slli %[i],%[v],22\nslli %[q],%[v],12\n"
 "srai %[i],%[i],22\nsrai %[q],%[q],22\n"
 WB_DBIT20(0) WB_DBIT20(1) WB_DBIT20(2) WB_DBIT20(3)
 WB_DBIT20(4) WB_DBIT20(5) WB_DBIT20(6) WB_DBIT20(7)
 : [x]"=&a"(x),[i]"=&a"(i),[q]"=&a"(q),[j]"=&a"(j),[r]"=&a"(r),
   [t]"=&a"(t),[w]"=&a"(w),[u]"=&a"(u),[v]"=&a"(v)
 : [p]"a"(p) : "memory");
 #undef WB_DBIT20
 return reverseOct[x];
}
// A short symmetric I/Q average is used only for CONNECT_IND. The
// separate discriminator below has no data corrections or predicted bits.
static inline __attribute__((always_inline)) void point3(const uint32_t* p,int& i,int& q){
 unsigned a=p[-1],b=p[0],c=p[1];
 i=(int32_t(a<<22)>>22)+(int32_t(b<<22)>>22)+(int32_t(c<<22)>>22);
 q=(int32_t(a<<12)>>22)+(int32_t(b<<12)>>22)+(int32_t(c<<12)>>22);
}
static __attribute__((noinline,optimize("O3"))) unsigned octSmooth(const uint32_t* p){
 int i,q;point3(p,i,q);
 unsigned v=0;
 for(unsigned j=0;j<8;++j,p+=20){
   int b,d,c,e;point3(p+10,b,d);point3(p+20,c,e);
   int z=(b-i)*(e-d)-(d-q)*(c-b);
   v|=unsigned(z>0)<<j;
   i=c;q=e;
 }
 return v;
}
// CONNECT_IND fills 344 us after the preamble. Until the first anchor
// there is enough time to search all candidate positions in this capture.
static __attribute__((noinline,optimize("O3"))) bool decodeConnect(Frame& f){
 constexpr unsigned fs=20,aa=0x8e89bed6u;
 if(f.samples<=344*fs)return false;
 const uint32_t* raw=(const uint32_t*)ram.raw;
 unsigned best=0,matches=0;
 int strength=-2147483647;
 for(unsigned off=0;off+344*fs<f.samples;off+=fs/5){
   const uint32_t* p=raw+off;
   unsigned m=0;int quality=0;
   for(unsigned k=0;k<24;++k,p+=fs){
     int v=vote<fs>(p);
     int score=((aa>>k)&1)?v:-v;
     m+=score>0;quality+=score;
     if(m+2<k)break;
   }
   if(m>matches||(m==matches&&quality>strength)){best=off;matches=m;strength=quality;}
 }
 f.match=matches;f.at=best;f.phase=1;
 if(matches<22)return false;
 // Channel filtering can move the optimum away from the strongest
 // correlation peak. Independently demodulate up to five symbol phases
 // of the same capture. Each candidate must pass its entire AA and CRC.
 for(int pass=0;pass<5;++pass){
   int shift=((pass+1)/2)*((pass&1)?4:-4);
   int at=int(best)+shift;
   if(at<1||unsigned(at)+344*fs+1>=f.samples)continue;
   const uint32_t* p=raw+at;
   bool match=true;
   for(unsigned i=0;i<4;++i,p+=8*fs){
     if(octSmooth(p)!=uint8_t(aa>>(8*i))){match=false;break;}
   }
   if(!match)continue;
   f.phase=2;
   f.data[0]=octSmooth(p)^mask[0];f.data[1]=octSmooth(p+160)^mask[1];
   if(f.data[1]!=34||(f.data[0]&0x8f)!=0x85)continue;
   for(unsigned j=2;j<39;++j)f.data[j]=octSmooth(p+j*160)^mask[j];
   f.phase=4;
   if(crc24(f.data,36,0xaaaaaa)!=le(f.data+36,3))continue;
   f.at=unsigned(at);f.header=34;f.phase=5;return true;
 }
 return false;
}
static void dumpFrame(const Frame& f){
 if(f.phase>=5){
  for(unsigned k=0;k<f.header+2;++k)Serial.printf("%02X",f.data[k]);
 }
}
// Listen for the falling edge using only the estimator registers while
// the E20 owns the lower bank. No DRAM reads in the capture bank until
// the recorder is explicitly disarmed. n is a hard upper bound.
static bool IRAM_ATTR __attribute__((noinline,optimize("O2"))) variable(Frame& f,unsigned n,unsigned base,unsigned threshold,unsigned minimum=197u,int dcI=0,int dcQ=0){
 constexpr unsigned ctl=0x6000057c;
 unsigned conf=(n+1)|0x8000;
 wr(E20,conf);wr(E20,conf|ARM);
 unsigned t=now();wr(E20,conf|ARM|TR);wr(E20,conf|ARM);
 unsigned quietCount=0;
 bool good=true;
 unsigned timeout=n*4+3600;
 // The shortest valid request after this ADV is SCAN_REQ. On this
 // profile its last bit is near 201 us from E20 start. A quiet interval
 // in the middle of a weak packet must not stop the recorder before it.
 while(now()-t<minimum*80){}
 while(!(rd(E20)&FIN)){
   while(rd(ctl)&DONE)if(now()-t>timeout){good=false;break;}
   if(!good)break;
   wr(ctl,base|2);
   while(!(rd(ctl)&DONE))if(now()-t>timeout){good=false;break;}
   int i=int32_t(rd(0x600005dc))>>9,q=int32_t(rd(0x600005e0))>>9;
   wr(ctl,base);
   i-=dcI;q-=dcQ;
   unsigned power=unsigned(i)*i+unsigned(q)*q;
   if(power<threshold)++quietCount;
   else if(n==8192||power>threshold*2u||!quietCount)quietCount=0;
   else --quietCount;
   if(!good)break;
   if(n==8192&&now()-t>=240*80){
     // SCAN_REQ is past. Preserve the full CONNECT_IND even during
     // brief fades before its last CRC bit.
     while(!(rd(E20)&FIN))if(now()-t>timeout){good=false;break;}
     break;
   }
   if(quietCount>=3)break;
   if(now()-t>timeout){good=false;break;}
 }
 unsigned delta=now()-t;
 unsigned report=rd(E24);
 wr(E20,conf);
 f.start=t;f.cut=delta;
 f.samples=(delta>100)?(delta-100)/4:0;
 if(f.samples>n)f.samples=n;
 if(f.samples>(report&0xffffu))f.samples=report&0xffffu;
 return good&&!(rd(E20)&ARM)&&f.samples>1400;
}
// Leading edge from the BB estimator. Limit polling to the current
// connection window, then use the access address for precise alignment.
static bool IRAM_ATTR __attribute__((noinline,optimize("O2"))) trigger(unsigned span,Frame& f,unsigned n){
 const uint32_t ctl=0x6000057c;
 unsigned save=rd(ctl)&~DONE;
 if(save&2u)return false;
 unsigned base=(save&0x7ffa0001u)|1u|(7u<<2);
 unsigned t=now(),bg=0,j=0,prior=0,prevLimit=0;
 const unsigned trial=f.trial;
 int dcI=0,dcQ=0,sumI=0,sumQ=0;
 wr(ctl,base);
 bool ok=true;
 do{
   while(rd(ctl)&DONE)if(now()-t>span+5000){ok=false;break;}
   if(!ok)break;
   wr(ctl,base|2);
   while(!(rd(ctl)&DONE))if(now()-t>span+5000){ok=false;break;}
   if(!ok)break;
   int i=int32_t(rd(0x600005dc))>>9,q=int32_t(rd(0x600005e0))>>9;
   wr(ctl,base);
   // Measure this channel's static I/Q offset after the synthesizer settles.
   // The estimator alone uses these offsets. Never alter the E20 samples.
   if(j<22){
    if(j>=6){
     sumI+=i;sumQ+=q;
     bg+=unsigned(i)*i+unsigned(q)*q;
     if(j==21){
       dcI=timing74::average16(sumI);dcQ=timing74::average16(sumQ);
       f.dc=unsigned(dcI)*dcI+unsigned(dcQ)*dcQ;
       bg=timing74::noise32(bg,sumI,sumQ,dcI,dcQ);
     }
    }
   }else{
    i-=dcI;q-=dcQ;
    unsigned pow=unsigned(i)*i+unsigned(q)*q;
    if(pow>f.energy){
     f.energy=pow;
     if(trial){f.floorAtPeak=1+(bg>>5);f.peakTime=now()-t;}
    }
    unsigned ref=1+(bg>>5);
    // Strong edges start immediately. Weaker bursts must exceed
    // the rolling floor twice. Do not rely on a single weak peak.
    const unsigned weak=timing74::openingThreshold(ref,trial);
    if((pow>ref*12u&&pow>1100u)||(prior>(trial?prevLimit:weak)&&pow>weak)){
      unsigned tail=timing74::tailThreshold(ref,pow);
      ok=variable(f,n,base,tail,f.guard,dcI,dcQ);
      f.gate=f.start-t;f.energy=pow;
      if(trial){f.floorAtPeak=ref;f.peakTime=f.gate;}
      break;
    }
    prevLimit=weak;
    prior=pow;bg=bg-(bg>>5)+(pow<ref*4u?pow:ref*4u);
   }
   ++j;
 }while(now()-t<span);
 wr(ctl,save);
 return ok&&(rd(ctl)&~DONE)==save;
}
// Fast rejection uses the same decision as oct20 on two separated bits.
// Never accept an address until all four bytes pass at the same phase.
static inline __attribute__((always_inline)) bool prefix(const uint32_t* p,unsigned aa){
 if(unsigned(vote<20>(p)>0)!=(aa&1u))return false;
 if(unsigned(vote<20>(p+80)>0)!=((aa>>4)&1u))return false;
 return oct20(p)==(aa&255);
}
// Bound the search around an estimated symbol position, then validate
// all four AA bytes at the midpoint. No payload fixes or CRC retries.
static __attribute__((noinline,optimize("O3"))) bool decodeAligned(Frame &f, bool scanReq){
 const uint32_t *raw=(const uint32_t*)ram.raw;
 uint32_t aa=scanReq?0x8e89bed6u:par.aa;
 // ADV response timing is fixed by the end of our own transmission.
 // A phone can have a different signal envelope than the bench central.
 // Search across the measured receive path delay, not from its RF tail.
 // Trigger position depends on signal rise time. Try the last valid
 // region first. A hit on one octet is only a candidate. Confirm all
 // 32 AA bits before touching the header, even on the fallback path.
 unsigned best=0;
 f.phase=1;
 for(unsigned band=0;band<(scanReq?1u:3u)&&!best;++band){
   unsigned lo=scanReq?620u:timing74::begin(aaHint,band);
   unsigned hi=scanReq?700u:timing74::end(aaHint,band);
   unsigned first=0,last=0;
   for(unsigned off=lo;off<=hi+8;off+=8){
     if(off<=hi&&prefix(raw+off,aa)){
       if(!first)first=off;
       last=off;
     }else if(first){
       // Rejoin runs that straddle a search band boundary.
       if(!scanReq&&first==lo&&lo>32&&oct20(raw+lo-8)==(aa&255))first-=8;
       if(!scanReq&&last==hi&&hi<416&&oct20(raw+hi+8)==(aa&255))last+=8;
       unsigned mid=(first+last)>>1;
       if(scanReq&&last>first)mid+=1;
       const uint32_t* cand=raw+mid;
       uint32_t rest=aa;
       unsigned i=0;
       for(;i<4;++i,cand+=160){
         if((rest&255)!=oct20(cand))break;
         rest>>=8;
       }
       if(i==4){best=mid;break;}
       first=last=0;
     }
   }
 }
 if(!best)return false;
 f.at=best;
 const uint32_t* p=raw+best+640;
 f.match=32;f.phase=2;
 if(best+960>=f.samples)return false;
 uint32_t crc=scanReq?0xaaaaaau:par.crc;
 unsigned limit=5;
 for(unsigned j=0;j<limit;++j,p+=160){
   unsigned x=oct20(p)^mask[j];
   f.data[j]=x;
   if(j==1){
     if(scanReq){
       if((f.data[0]&0x8f)!=0x83||x!=12)return false;
     }else if(!(f.data[0]&3)||x>27)return false;
     f.phase=3;f.header=x;limit=5+x;
     if(best+20*(32+8*limit)>=f.samples)return false;
   }
   if(j<limit-3)crc=(crc>>8)^lut[uint8_t(crc^x)];
 }
 f.phase=4;
 const uint8_t *q=f.data+limit-3;
 if(crc!=(q[0]|(q[1]<<8)|(q[2]<<16)))return false;
 f.phase=5;return true;
}
// Convert the acquisition start from the temporary divider back to
// nominal CPU ticks. Calibrated at 160 MHz with the lab SDK and clock.
static inline __attribute__((always_inline)) unsigned origin(const Frame& f,unsigned sw){
 return sw-(sw-f.start)*2-2660;
}
// Receive SCAN_REQ or CONNECT_IND after the same connectable ADV.
// A short burst does not authorize a response until its address, type,
// length, AdvA and CRC have all been checked against the current frame.
static bool IRAM_ATTR __attribute__((noinline)) advCapture(Frame& f){
 unsigned ps=xt_rsil(15);
 scan::Radio radio;radio.open();
 bool ok=radio.tx()&&push(ram.seq[0]);
 if(ok){
  ok=radio.receive();
  scan::hop(scan::rxWord[airChannel]);unsigned from=now();
  ok=ok&&scan::finishHop(from,scan::rxWord[airChannel]);
  if(ok){
   constexpr unsigned ctl=0x6000057c;
   const unsigned save=rd(ctl)&~DONE,base=(save&0x7ffa0001u)|1u|(7u<<2);
   const unsigned baud=U0D;
   unsigned slow=now();
   ok=!(save&2u)&&clockSet(0x48,0x91);U0D=(baud+1)/2;
   if(ok){
    wr(ctl,base);
    while(int32_t(now()-(slow+3700))<0){}
    ok=variable(f,8192,base,(phone&&!fullWindow)?375:0);
    wr(ctl,save);
    ok=ok&&(rd(ctl)&~DONE)==save;
   }
   unsigned sw=now();
   bool back=clockSet(0x88,0x91);U0D=baud;
   if(!back){back=restore();ok=false;}
   if(!back)safe=false;
   ok=ok&&back;
   f.delay=origin(f,sw);
   if(ok&&phone&&f.cut>182*80&&f.cut<265*80){
     scan::hop(cfg[airChannel]);unsigned a=now();
     bool req=decodeAligned(f,true);
     ok=scan::finishHop(a,cfg[airChannel]);
     if(ok&&req){
       for(unsigned i=0;i<6;++i)if(f.data[i+8]!=BleWave::ADDRESS[i])req=false;
       if(!req)f.phase=4;
     }
     if(ok&&req){
       const unsigned due=f.delay+(f.at+168*20)*8+150*us;
       f.slack=int32_t(due-now());
       if(f.slack>2750){
         ok=radio.tx();count=scan::rspCount;
         f.slack=int32_t(due-now());
         if(ok&&f.slack>320){
           ok=push(scan::response,due,true);
           if(ok){f.phase=7;++sent;}
         }
       }
     }
   }
  }
 }
 if(!radio.close()||!nominal())safe=false;
 xt_wsr_ps(ps);
 return safe&&ok&&!ioBad;
}
static bool IRAM_ATTR __attribute__((noinline)) dataEvent(Frame& f,unsigned txword,unsigned span,unsigned &anchor){
 unsigned n=6200;
 unsigned ps=xt_rsil(15);
 scan::Radio r;r.open();
 bool ok=r.receive();
 unsigned baud=U0D,slow=now();
 ok=ok&&clockSet(0x48,0x91);U0D=(baud+1)/2;
 if(ok)ok=trigger(span*80,f,n);
 unsigned sw=now();
 bool back=clockSet(0x88,0x91);U0D=baud;
 if(!back){back=restore();ok=false;}
 if(!back)safe=false;
 f.rest=now()-sw;
 anchor-=(sw-slow)+6740;
 if(ok&&back&&f.samples){
   scan::hop(txword);unsigned a=now();
   bool got=decodeAligned(f,false);
   f.decodeTicks=now()-a;
   ok=scan::finishHop(a,txword);
   if(f.phase>=2){
     // The AA establishes timing, including for a bad or incomplete PDU.
     // Measured sw-to-nominal transition latency in the 160 MHz
     // timebase, including the E20 tail. Valid only on the lab profile.
     const unsigned ref=origin(f,sw)+(f.at-160)*8;
     f.start=ref;
   }
   if(ok&&got&&termSent&&!link.retry((f.data[0]>>2)&3u)){
     f.phase=6; // Our terminate was acknowledged. No further TX.
   }else if(ok&&got){
     unsigned due=f.start+(80+8*f.header+150)*us;
     f.slack=int32_t(due-now());
     if(f.slack>2100){
       ok=r.tx();f.slack=int32_t(due-now());
       if(ok&&f.slack>320){
         ok=send((f.data[0]>>2)&3u,due);
         if(ok)f.phase=7;
       }
     }
   }
 }
 if(!r.close()||!nominal())safe=false;
 xt_wsr_ps(ps);
 return ok&&safe&&!ioBad;
}
static bool connected,closing;
static char serialLine[32];
static unsigned serialLen;
static bool overflow;
static bool __attribute__((noinline,section(".irom0.text.phoneSerial"))) pollPhone(){
 while(Serial.available()){
  int c=Serial.read();
  if(c=='\r')continue;
  if(c!='\n'){
   if(c<32||c>126||serialLen>=sizeof(serialLine)-1)overflow=true;
   else serialLine[serialLen++]=c;
   continue;
  }
  serialLine[serialLen]=0;
  unsigned n=serialLen;
  bool bad=overflow;serialLen=0;overflow=false;
  if(bad){Serial.println("ERR COMMAND");continue;}
  if(!n)continue;
  if(!strcmp(serialLine,"STOP")){
    stopped=true;
    if(!connected)return false;
    closing=true;continue;
  }
  if(!strcmp(serialLine,"STATUS")){status();continue;}
  if(connected&&!closing&&phone&&n>=7&&n<=26&&!strncmp(serialLine,"VALUE ",6)){
    auto &db=link.db;unsigned len=n-6;
    if(db.length!=len||memcmp(db.bytes,serialLine+6,len)){
     memcpy(db.bytes,serialLine+6,len);db.length=len;
     // Current event has already been prepared. Stage on next incoming().
     link.pendingChange=db.cccd!=0;
    }
    Serial.printf("OK VALUE len=%u cccd=%u\n",len,db.cccd);
  }else Serial.println("ERR BUSY");
 }
 return true;
}
static bool waitAt(unsigned at){
 while(int32_t(at-now())>int(2500*us)){
  if(Serial.available()&&!pollPhone())return false;
  delay(1);
 }
 while(int32_t(at-now())>0){}
 return true;
}
static unsigned txTable[37];static int offs[37];
static bool follow(unsigned anchor,const Frame& advert){
 bool healthy=true;
 bool announce=true;
 link.reset();pending={};connected=true;closing=false;termSent=false;aaHint=phone?240:344;
 unsigned indicationAt=0,closeTime=0,closeLimit=0;
 unsigned interval=par.period*1250*us;
 timing74::Clock clock;
 clock.age=1+par.offset;
 bool acquiring=true;
 unsigned weakStarts=0,realigns=0,missed=0,late=0,crcReject=0;
 unsigned reads=0,writes=0,readLen=0,writeLen=0;
 unsigned guard=76;
 // The radio timebase wraps every 26.84 s. Compare only short deltas.
 // The Instant counts in 16 bits, CSA #1 continues independently.
 for(unsigned ev=0;!link.terminate;++ev){
  if(clock.expired(ev,par.timeout)&&!(pending.timing.active&&pending.timing.instant==uint16_t(ev)))break;
  // No new ATT transaction on this bearer after an indication timeout.
  // Queue a termination at a safe point before computing the four waveforms.
  if(!closing&&link.awaitingConfirm&&millis()-indicationAt>=30000u){
    Serial.println("ATT_TIMEOUT");closing=true;
  }
  if(closing){
   if(!closeLimit)closeLimit=8*par.timeout;
   if(closeTime>=closeLimit)break;
   closeTime+=par.period;
   link.pendingChange=false;link.queued.id=3;link.queued.len=2;
   link.queued.bytes[0]=2;link.queued.bytes[1]=0x13;
  }
  if(pending.channels.active&&pending.channels.instant==uint16_t(ev)){
    mapChannels(pending.channels.map);pending.channels.active=false;
    Serial.printf("MAP_APPLIED ev=%u n=%u\n",ev,par.n);
  }
  if(pending.timing.active&&pending.timing.instant==uint16_t(ev)){
    auto &u=pending.timing;
    anchor+=u.offset*1250*us;clock.instant(u.offset);
    par.win=u.win;par.offset=u.offset;par.period=u.period;
    par.timeout=u.timeout;par.latency=u.latency;
    interval=par.period*1250*us;
    u.active=false;acquiring=true;
    if(par.period>=16)Serial.printf("UPDATE_APPLIED ev=%u interval=%u offset=%u win=%u\n",ev,par.period,par.offset,par.win);
  }
  unsigned ch=channel(ev);
  if(int32_t(now()-anchor)>int(1200*us)){anchor+=interval;clock.elapse(par.period);++missed;yield();continue;}
  unsigned t0=now();
  unsigned mhz=2404+2*ch+(ch>=11?2:0);
  unsigned rxword,txword;int hz,hzrx;
  txword=txTable[ch];hz=offs[ch];
  if(!synth(mhz-1,rxword,hzrx)){Serial.println("FAIL TUNE");healthy=false;break;}
  unsigned t1=now();prepareData(ch,hz);memset((void*)ram.raw,0,8192*4);unsigned t2=now();
  unsigned widen=clock.widen(par.ppm);
  if(widen+150>=par.period*625u)break;
  unsigned lead=(acquiring?550u:245u)+widen;
  unsigned span=(acquiring?1100u+par.win*1250u:480u)+2*widen;
  unsigned target=anchor-lead*us;
  if(!waitAt(target))break;
  int pre=int32_t(now()-target);
  Frame f{};
  f.trial=timing74::trial(ev,link.countRx);
  f.guard=f.trial?guard:76u;
  bool ok=true;
  if(pre<(int)(span*us))ok=dataEvent(f,txword,span,anchor);
  if(f.trial&&f.phase>=2)guard=timing74::guardUs(f.phase,f.header);
  // UART divisors change during E20 RX. Announce the connection just
  // after the first RX window, with time for the UART FIFO to drain.
  if(announce&&par.period<16){
    announce=false;
    Serial.printf("ADV7 i=%u ch=%u CONNECT interval=%u\n",completed,37+airChannel,par.period);
  }else if(announce){
    announce=false;
    Serial.printf("ADV7 i=%u ch=%u CONNECT aa=%08x crc=%06x win=%u off=%u interval=%u hop=%u channels=%u latency=%u init_random=%u",completed,37+airChannel,par.aa,par.crc,par.win,par.offset,par.period,par.hop,par.n,par.latency,(advert.data[0]>>6)&1);
    if(!phone){Serial.print(" pdu=");dumpFrame(advert);}
    Serial.println();
  }
  int shift=0;
  const bool timed=f.phase>=2;
  const bool valid=f.phase>=5;
  if(f.gate&&f.energy<=1600)++weakStarts;
  if(f.phase==4)++crcReject;
  if(f.phase==5){
   ++late;
   if(phone&&par.period>=24&&(late<5||!(late%32)))
    Serial.printf("LATE ev=%u len=%u at=%u cut=%u dsp=%u slack=%d e=%u\n",ev,f.header,f.at,f.cut,f.decodeTicks,f.slack,f.energy);
  }
  if(timed){
   shift=int32_t(f.start-anchor);
   aaHint=timing74::pivot(acquiring?f.at:(f.at*2u+aaHint+1u)/3u);
   anchor=f.start;acquiring=false;
   if(!valid)++realigns;
  }else ++missed;
  clock.observe(timed,valid);
  if(f.phase==6){link.terminate=true;link.reason=0x16;}
  if(f.phase==7){
   bool sentClose=closing&&link.queued.id==3&&link.queued.len==2&&
      link.queued.bytes[0]==2&&!link.retry((f.data[0]>>2)&3);
   unsigned priorInd=link.countIndicate;
   link.incoming(f.data,2+f.header);
   // Count only successful access to this characteristic. Ignore
   // discovery, CCCD and errors. Never output a phone's value or address.
   if(link.accepted&&(f.data[0]&3)==2&&f.header>=7&&f.data[4]==4&&f.data[5]==0&&
      f.data[7]==9&&f.data[8]==0&&f.data[2]+4u==f.header&&!f.data[3]){
     unsigned op=f.data[6];
     const auto& answer=link.queued;
     if(op==0x0a&&answer.id==2&&answer.len>=5&&answer.bytes[4]==0x0b){
        ++reads;readLen=answer.len-5;
     }
     if((op==0x12&&answer.id==2&&answer.len==5&&answer.bytes[4]==0x13)||
        (op==0x52&&f.header>7&&f.header<=27)){
        ++writes;writeLen=f.header-7;
     }
   }
   if(priorInd!=link.countIndicate)indicationAt=millis();
   if(sentClose)termSent=true;
   if(link.accepted&&(f.data[0]&3)==3&&f.header&&f.data[2]<=1){
    if(pending.queueNow(f.data+2,f.header,ev)){
     // At the instant this packet already provides the new anchor.
     if(f.data[2]==0){
      auto &u=pending.timing;
      par.period=u.period;par.win=u.win;par.offset=u.offset;
      par.latency=u.latency;par.timeout=u.timeout;
      interval=par.period*1250*us;u.active=false;
     }else{mapChannels(pending.channels.map);pending.channels.active=false;}
    }else if(!pending.queue(f.data+2,f.header,ev)){
     if(f.data[2]==1&&f.header==8){
      const unsigned when=le(f.data+8,2);
      Serial.printf("MAP_REJECT ev=%u instant=%u past=%u active=%u valid=%u\n",
        ev,when,v72::Schedule::past(when,ev),pending.channels.active,v72::validMap(f.data+3));
     }
     Serial.printf("FAIL PROCEDURE ev=%u op=%u\n",ev,f.data[2]);
     link.terminate=true;link.reason=0x28;
    }else if(f.data[2]==0){
     const auto &u=pending.timing;
     if(par.period>=12)Serial.printf("UPDATE ev=%u instant=%u interval=%u offset=%u win=%u\n",ev,u.instant,u.period,u.offset,u.win);
     else Serial.printf("UP %u %u %u\n",u.instant,u.period,u.offset);
    }else Serial.printf("MAP ev=%u instant=%u\n",ev,pending.channels.instant);
   }
  }
  if(!phone&&par.period>=24){
  Serial.printf("LL %u ch=%u synth=%u prep=%u pre=%d st=%u m=%u at=%u e=%u gate=%u len=%u dsp=%u rest=%u slack=%d shift=%d rx=",ev,ch,t1-t0,t2-t1,pre,f.phase,f.match,f.at,f.energy,f.gate,f.header,f.decodeTicks,f.rest,f.slack,shift);
  dumpFrame(f);
  if(f.phase==7){
   Serial.print(" tx=");
   for(unsigned i=0;i<link.txLen;++i)Serial.printf("%02X",link.tx[i]);
  }
  Serial.println();
  }else if(par.period>=12&&((ev<6&&par.period>=24)||!(ev%64)||(f.phase==7&&(f.data[0]&3)!=1))){
    Serial.printf("DATA ev=%u ch=%u st=%u rx=%u att=%u len=%u e=%u at=%u r=%u w=%u\n",ev,ch,f.phase,link.countRx,link.countAtt,f.header,f.energy,f.at,reads,writes);
    if(f.trial&&par.period>=36&&f.phase!=7)
     Serial.printf("ACQ ev=%u p=%u bg=%u t=%u n=%u min=%u dc=%u pre=%d\n",ev,f.trial,f.floorAtPeak,f.peakTime/80,f.samples,f.guard,f.dc,pre/160);
  }
  if(!ok||!safe){Serial.println("FAIL RF");healthy=false;break;}
  anchor+=interval;clock.elapse(par.period);
  yield();
 }
 connected=false;
 Serial.printf("RXSTATS weak=%u adjust=%u miss=%u crc=%u late=%u reads=%u writes=%u read_len=%u write_len=%u\n",weakStarts,realigns,missed,crcReject,late,reads,writes,readLen,writeLen);
 Serial.printf("PUSH notify=%u indicate=%u confirm=%u cccd=%u\n",link.countNotify,link.countIndicate,link.countConfirm,link.db.cccd);
 Serial.printf("LINK rx=%u ctrl=%u att=%u dup=%u retry=%u bad=%u busy=%u term=%u reason=%u\n",link.countRx,link.countCtrl,link.countAtt,link.countDup,link.countRetry,link.countBad,link.countBusy,link.terminate,link.reason);
 return healthy&&safe&&!ioBad;
}
static bool __attribute__((noinline,section(".irom0.text.phoneScan"))) prepareScan(unsigned k){
 const uint8_t info[4]={3,0x19,0,0};  // Appearance, unknown
 scan::rspCount=BleWave::generate(37+k,rate,offsets[k],skew,radius,
  [](unsigned j,int i,int q){scan::response[j]={uint32_t((int(cx)+i)<<5),uint32_t(((int(cy)-q)<<5)|4)};},
  info,sizeof(info),0x44);
 return scan::rspCount==320;
}
static void __attribute__((noinline,section(".irom0.text.serve"))) serve(bool open=false,bool single=false,bool useFull=false,bool repeat=false){
 if(!canCapture()||uint32_t(scan::response)<0x3fff0000u||strcmp(system_get_sdk_version(),"2.2.2-dev(38a443e)")){Serial.println("ERR PROFILE");return;}
 // PHONEFULL is a diagnostic profile. Do not interrupt the 409.6 us
 // capture to answer SCAN_REQ. The name and UUID are in ADV_IND itself.
 fullWindow=useFull;
 phone=open;stopped=false;connected=false;overflow=false;serialLen=0;active=true;
 unsigned num=phone&&!single?3:1;
 mode=num==3?0:37;completed=sent=0;
 if(!prepare()||!nominal()){end("ERR PREP");return;}
 for(unsigned k=0;k<num;++k){
  unsigned old=cfg[k];int hz=offsets[k];
  if(!tune(k,true,true)){end("ERR RXLO");return;}
  scan::rxWord[k]=cfg[k];cfg[k]=old;offsets[k]=hz;
 }
 initcrc();initWave();
 for(unsigned i=0;i<37;++i){
  if(!synth(2404+2*i+(i>=11?2:0),txTable[i],offs[i])){end("ERR LUT");return;}
  yield();
 }
 uint8_t payload[31]={2,1,4,9,9,'W','E','M','O','8','2','6','6',17,7};
 if(phone){payload[2]=6;memcpy(payload+15,v7::gatt::service,16);}
 unsigned adSize=phone?31:13;
 Serial.println(repeat?"OK PHONE ADV37-39 AUTO":useFull?"OK PHONE ADV37 FULL":phone?(single?"OK PHONE ADV37":"OK PHONE ADV37-39"):"OK GATT ADV37");Serial.flush();
 unsigned opened=millis(),scans=0,replies=0,addr=0,hdr=0,wrong=0,full=0;
 unsigned keepFullUntil=0,restarts=0;
 while(phone?auto75::remainingMs(opened,millis(),repeat)>0:(completed<48)){
  bool again=false;
  const unsigned t=now();
  for(unsigned k=0;k<num;++k){
   // Give CONNECT_IND extra opportunities after a scan response,
   // but keep discovery available on all three advertising channels.
   fullWindow=useFull||(phone&&completed<keepFullUntil&&((completed+k)%3u)!=0);
   airChannel=k;whiten(37+k);
   count=BleWave::generate(37+k,rate,offsets[k],skew,radius,
    [](unsigned j,int i,int q){ram.seq[0][j]={uint32_t((int(cx)+i)<<5),uint32_t(((int(cy)-q)<<5)|4)};},payload,adSize,0x40);
   ram.raw[WORDS]=0x16487531;
   if(count!=16*(16+adSize)||!tune(k,false)){end("ERR TXLO");return;}
   if(phone&&!fullWindow&&!prepareScan(k)){end("ERR SCANRF");return;}
   Frame f{};
   if(!advCapture(f)){end("ERR ADVRF");return;}
   ++sent;
   if(f.match==32)++addr;
   if(f.phase>=3)++hdr;
   if(f.phase==4)++wrong;
   if(f.samples>=7582)++full;
   if(f.phase>=5){++scans;if(f.phase==7){++replies;keepFullUntil=completed+61;}}
   if(f.phase==2&&f.match==32&&(f.data[0]&0x8f)==0x85&&f.data[1]==34){
    keepFullUntil=completed+61;
    // A partial header is a hint only. It must never open a connection.
   }
   bool decoded=f.samples>6881&&decodeConnect(f);
   bool req=decoded&&params(f.data);
   if(req){
    unsigned initial=f.delay+8*(f.at+344*20);
    unsigned target=initial+(1+par.offset)*1250*us;
    const bool healthy=follow(target,f);
    if(safe&&!tune(0,false))safe=false;
    // Drain the previous link's summary and check for a queued STOP before
    // advertising again. Do not reinitialize Wi-Fi or reset the five minutes.
    if(repeat&&healthy&&safe&&!stopped){
     Serial.flush();
     if(Serial.available())pollPhone();
    }
    const unsigned left=auto75::remainingMs(opened,millis(),repeat);
    if(auto75::rearm(repeat,left,stopped,healthy&&safe&&quiet()&&nominal())){
     scans=replies=addr=hdr=wrong=full=completed=sent=keepFullUntil=0;
     Serial.printf("REARM n=%u left_ms=%u\n",++restarts,left);
     Serial.flush();yield();
     again=true;break;
    }
    end(!safe?"ERR RESTORE":!healthy?"ERR RF":stopped?"OK STOP":"OK END");return;
   }
  }
  if(again)continue;
  if(phone&&!(completed%20))Serial.printf("ADVERTISING events=%u tx=%u scan=%u rsp=%u aa_ok=%u hdr_ok=%u invalid=%u full=%u\n",completed+1,sent,scans,replies,addr,hdr,wrong,full);
  if(!waitAt(t+(100+os_random()%11)*1000*us))break;
  ++completed;
 }
 if(safe&&!tune(0,false))safe=false;
 end(!safe?"ERR RESTORE":stopped?"OK STOP":"OK NO_LINK");
}
}
