// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// All non-default BB clock writes are bracketed by a readback and
// restoration. No SDK/UART call while the BB clock is changed.
constexpr uint32_t QS=0x6000036c,QR=0x60000370,RTC=0x6000071c,DPR=0x3ff00014;
static inline void IRAM_ATTR barrier(){asm volatile("memw\nisync":::"memory");}
static bool IRAM_ATTR nominal(){
  return (rd(0x60000628)&0x8c)==0x88 && (rd(DPR)&1) && ir(103,4,1)==0x88&&
     ir(103,4,2)==0x91 && (ir(98,1,7)&128) && !ioBad;
}
static bool IRAM_ATTR __attribute__((noinline)) clockSet(unsigned div,unsigned n){
  // Switch the BB divider from the undoubled CPU clock, as in the
  // previously validated V16 clock transition. Leave the second divider
  // alone when it already matches. Never touch flash or UART in this gap.
  const uint32_t initial=rd(DPR);
  wr(DPR,initial&~1u);barrier();
  iw(103,4,1,div);
  if(ir(103,4,2)!=n)iw(103,4,2,n);
  barrier();
  uint32_t t=tick();while(tick()-t<1800){}
  wr(DPR,initial);barrier();
  return ir(103,4,1)==div&&ir(103,4,2)==n&&(ir(98,1,7)&128)&&!ioBad;
}
static bool IRAM_ATTR __attribute__((noinline)) restore(){
  bool ok=clockSet(0x88,0x91);
  if(!ok)ok=clockSet(0x88,0x91);
  return ok&&nominal();
}
struct Meter {
  unsigned cycles,xtal,spent,fills,dup,changes;
  void IRAM_ATTR measure(){
    constexpr unsigned n=240;
    wr(QS,n);barrier();
    uint32_t r=rd(RTC),t=tick();
    while(rd(RTC)==r)if(tick()-t>160000)return;
    r=rd(RTC);t=tick();wr(QS,n|0x80000000u);barrier();
    bool busy=false;
    while(tick()-t<1200000){
      uint32_t v=rd(QR);
      if(!(v>>31)){busy=true;continue;}
      if(!busy)continue;
      cycles=tick()-t;
      if((rd(RTC)-r)-n<=1u)xtal=v&0xfffff;
      break;
    }
    wr(QS,n);barrier();
  }
  unsigned cpu(){return xtal?unsigned(uint64_t(cycles)*26000u/xtal):0;}
};
static void diagnose(unsigned div,unsigned n){
  if(!canCapture()||!receiver(38)){end("ERR PREP");return;}
  Meter m{},after{};
  Serial.flush();delayMicroseconds(180);
  unsigned ps=xt_rsil(15); Window w;
  bool on=w.open(3);
  bool ready=on&&nominal();
  bool set=ready&&clockSet(div,n);
  if(set){
    m.measure();
    for(unsigned i=0;i<12;++i){
      unsigned t=tick();
      if(sampleBlock())break;
      m.spent+=tick()-t;++m.fills;
    }
  }
  bool back=ready&&restore();
  if(back)after.measure();
  bool closed=w.close();
  xt_wsr_ps(ps);
  if(!closed||!back)safe=false;
  if(m.fills){
    for(unsigned j=1;j<WORDS;++j){
      unsigned delta=ram.raw[j]^ram.raw[j-1];
      if(!delta&&!(j&1))++m.dup;
      if(delta&0xfffffu)++m.changes;
    }
  }
  bool ok=releaseRadio();
  Serial.printf_P(PSTR("CLOCK reg=%02x,%02x set=%u clk_kHz=%u ticks=%u xtal=%u fills=%u avg=%u dup=%u changes=%u restored=%u nominal=%u\n"),
      div,n,set,m.cpu(),m.cycles,m.xtal,m.fills,m.spent/(m.fills?m.fills:1),m.dup,m.changes,ok,after.cpu());
  status();
}
struct Proof {unsigned ch,fs,lead; SoloRx::Result r;int8_t d[1672];};
static Proof proof;
static int8_t soft[1672];
static void dump(){
  if(!proof.ch){Serial.println(F("ERR NO CAPTURE"));return;}
  auto &r=proof.r;
  Serial.printf_P(PSTR("SOLO ch=%u samplesPerUs=%u leadQ=%u startQ=%u errors=%u sync=%d pdu="),proof.ch,proof.fs,proof.lead,r.startQ,r.errors,r.sync);
  for(unsigned j=0;j<r.len+2u;++j)Serial.printf_P(PSTR("%02X"),r.pdu[j]);
  Serial.print(F("\nSOFT "));
  constexpr char alphabet[]="0123456789ABCDEF";
  for(unsigned i=0;i<SoloRx::samples(proof.fs)+proof.lead;++i){
    unsigned v=uint8_t(proof.d[i]); Serial.write(alphabet[v>>4]);Serial.write(alphabet[v&15]);
    if(!(i&127u))yield();
  }
  Serial.println(F("\nOK DUMP"));
}
struct Totals {unsigned blocks,attempts,crc,matched,noise,maxe,fail[7],halt,error,cycles,scouts,bg,bg32,lastPower,peerPower,seenAt;};
static Totals stats;
static unsigned IRAM_ATTR __attribute__((noinline)) energy(){
  unsigned e=0;
  const uint32_t *p=(const uint32_t*)ram.raw;
  for(unsigned k=1;k<8192;k+=127){
    uint32_t v=p[k];int i=int32_t(v<<22)>>22,q=int32_t(v<<12)>>22;
    e+=i*i+q*q;
  }
  return e/65;
}
// During a listen group the receiver is read-only on RF. A leading-energy
// trigger may clip some of the preamble, never synthesize a missing bit.
// 2 = integrated power, 4 = I/Q sums.
static bool IRAM_ATTR __attribute__((noinline)) waitSignal(unsigned profile){
  constexpr uint32_t ctrl=0x6000057c;
  const uint32_t saved=rd(ctrl)&~DONE;
  const unsigned base=(saved&0x7ffa0001u)|1u|(7u<<2);
  if(saved&2u){stats.error=6;return false;}
  // After an addressed CRC-valid frame, reject much weaker triggers for
  // a short interval. Forget that floor automatically if the peer fades.
  const unsigned age=uint32_t(tick()-stats.seenAt);
  if(age>=120000000u)stats.peerPower=0;
  const unsigned keep=age<36000000u?stats.peerPower/3u:
                      age<72000000u?stats.peerPower/6u:stats.peerPower/12u;
  wr(ctrl,base);
  bool taken=false;
  uint32_t t=tick(),s=0,v=0;
  do{
    unsigned power;
    {
      while(rd(ctrl)&DONE)if(tick()-t>410000u){stats.error=8;break;}
      if(stats.error)break;
      wr(ctrl,base|2u);
      while(!(rd(ctrl)&DONE))if(tick()-t>410000u){stats.error=9;break;}
      if(profile==2)power=rd(0x600005e4);
      else{
        int32_t i=int32_t(rd(0x600005dc))>>9,q=int32_t(rd(0x600005e0))>>9;
        power=uint32_t(i)*i+uint32_t(q)*q;
      }
      wr(ctrl,base);
      if(stats.error)break;
    }
    ++s;
    if(power>v)v=power;
    // Seed from a complete 32-point interval. Keep the EMA in units
    // of 1/32 to prevent rounding from locking the estimate near zero.
    if(stats.scouts+s<=32u){
      stats.bg32+=power;
      stats.bg=(stats.bg32+31u)>>5;
      continue;
    }
    if(power>stats.bg*14u&&power>keep){
      if(sampleBlock())stats.error=1;
      else{++stats.blocks;taken=true;stats.lastPower=power;}
      break;
    }
    // Limit each innovation, including high outliers when the peer is
    // present. A low first sample must never stop upward adaptation.
    const unsigned cap=stats.bg*5u+1u;
    stats.bg32=stats.bg32-(stats.bg32>>5)+(power<cap?power:cap);
    stats.bg=1u+(stats.bg32>>5);
  }while(tick()-t<380000u);
  {
    wr(ctrl,base);wr(ctrl,saved);
    if((rd(ctrl)&~DONE)!=saved){safe=false;stats.error=10;}
  }
  if(v>stats.maxe)stats.maxe=v;
  stats.scouts+=s;
  return taken;
}

static bool IRAM_ATTR __attribute__((noinline)) detect(unsigned profile,unsigned &slowerTicks){
  uint32_t ps=xt_rsil(15);
  Window w;
  bool good=w.open(3);
  bool hot=false;
  const unsigned baud=U0D;
  const bool change=profile&&good&&nominal();
  unsigned switched=0;
  if(profile){
    if(change)switched=tick();
    good=change&&clockSet(0x48,0x91);
    // Peripheral clock halves with BBPLL. Keep the wire at 115200 bit/s.
    if(good)U0D=(baud+1)/2;
  }
  if(good){
    unsigned t=tick();
    if(profile>=2)hot=waitSignal(profile);
    else
    for(unsigned j=0;j<11;++j){
      if(sampleBlock()){stats.error=1;break;}
      ++stats.blocks;
      unsigned eng=energy();
      if(eng>stats.maxe)stats.maxe=eng;
      if(!stats.noise)stats.noise=eng+1;
      if(eng>stats.noise*5u){hot=true;break;}
      if(eng<stats.noise*3u)stats.noise=(15*stats.noise+eng+8)/16;
    }
    stats.cycles+=tick()-t;
  }else stats.error=2;
  if(change){
    slowerTicks=tick()-switched;
    if(!restore()){safe=false;stats.error=3;}
    U0D=baud;
    if(U0D!=baud){safe=false;stats.error=11;}
  }
  if(!w.close()&&!stats.error)stats.error=4;
  xt_wsr_ps(ps);
  return hot;
}
static void listen(unsigned ch,unsigned seconds,unsigned profile){
  if(!canCapture()){Serial.println(F("ERR BANK"));return;}
  proof.ch=0;stats={};
  if(profile&&(!nominal()||U0D<690||U0D>699)){Serial.println(F("ERR CLOCK"));return;}
  if(!receiver(ch)){end("ERR PREP");return;}
  unsigned fs=profile?20:40;
  Serial.printf_P(PSTR("OK LISTEN ch=%u sec=%u fs=%u profile=%u\n"),ch,seconds,fs,profile);
  Serial.flush();delayMicroseconds(180);
  uint32_t last=micros(),elapsed=0,carry=0;
  // Bound radio time, including time spent at the temporary slower clock.
  while(elapsed<seconds*1000000u){
    if(Serial.available()){stats.halt=1;break;}
    // micros() advances at half rate during the slower BBPLL interval.
    // CCOUNT runs at 80 MHz there. Add the missing half interval only.
    unsigned slow=0;
    bool event=detect(profile,slow);
    unsigned now=micros();
    carry+=slow;
    elapsed+=uint32_t(now-last)+carry/160u;
    carry%=160u;last=now;
    if(stats.error)break;
    if(event){
      ++stats.attempts;
      SoloRx::Result r;
      unsigned lead=profile>=2?32u:0u;
      bool valid;
      if(lead){
        memset(soft,0,lead);
        SoloRx::detail::discriminate<5>(ram.raw,soft+lead);
        valid=SoloRx::decodeSoft(soft,1638+lead,ch,r);
      }else valid=SoloRx::decode(ram.raw,fs,ch,r,soft);
      if(valid)++stats.crc;
      else if(r.fault<7)++stats.fail[r.fault];
      if(valid&&!memcmp(r.addr,peer,6)){
        ++stats.matched;
        stats.peerPower=stats.peerPower?(3*stats.peerPower+stats.lastPower)/4:stats.lastPower;
        stats.seenAt=tick();
        proof.ch=ch;proof.fs=fs;proof.r=r;proof.lead=lead;
        memcpy(proof.d,soft,SoloRx::samples(fs)+lead);
        Serial.printf_P(PSTR("ADV ch=%u addr=%02X:%02X:%02X:%02X:%02X:%02X name="),ch,
          r.addr[5],r.addr[4],r.addr[3],r.addr[2],r.addr[1],r.addr[0]);
        for(unsigned k=0;k<31&&r.name[k];++k){
          char c=r.name[k];Serial.write(c>=32&&c<127?c:'?');
        }
        Serial.printf_P(PSTR(" crc=OK startQ=%u sync=%d power=%u pdu="),r.startQ,r.sync,stats.lastPower);
        for(unsigned j=0;j<r.len+2u;++j)Serial.printf_P(PSTR("%02X"),r.pdu[j]);
        Serial.println();
        Serial.flush();delayMicroseconds(180);
      }
    }
    yield();
  }
  if(!releaseRadio()&&!stats.error)stats.error=5;
  if(stats.halt){
    // Any input cancels LISTEN. Discard that line, never reinterpret its
    // tail as a fresh command after returning to the command parser.
    while(Serial.available())Serial.read();
  }
  Serial.printf_P(PSTR("RX blocks=%u tries=%u crc=%u matched=%u noise=%u max=%u miss=%u header=%u short=%u bad=%u cycles=%u scouts=%u bg=%u ms=%u error=%u halt=%u\n"),
       stats.blocks,stats.attempts,stats.crc,stats.matched,stats.noise,stats.maxe,stats.fail[2]+stats.fail[3],stats.fail[4],stats.fail[5],stats.fail[6],stats.cycles,stats.scouts,stats.bg,elapsed/1000u,stats.error,stats.halt);
  Serial.println(stats.error?"ERR LISTEN":"OK RXEND");if(stats.halt)Serial.println(F("OK STOP"));status();
}

