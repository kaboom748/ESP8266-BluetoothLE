// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// Included in wb after Receiver.h. Passive estimator only. No E20/E28 writes.
namespace estbench {
constexpr uint32_t ctl=0x6000057cu, sumI=0x600005dcu, sumQ=0x600005e0u;
constexpr unsigned count=256;
struct Row {
  unsigned n,cycles,changes,nonzero,err;
  bool restored;
};
static inline __attribute__((always_inline)) bool waitLevel(bool high,uint32_t t){
  // Bound each conversion even if the peripheral stops responding.
  while(bool(rd(ctl)&DONE)!=high)if(tick()-t>4096u)return false;
  return true;
}
static Row IRAM_ATTR __attribute__((noinline)) sample(unsigned modeBit,unsigned width){
  Row r{};
  uint32_t ps=xt_rsil(15);
  const uint32_t mac=rd(MAC);
  wr(MAC,0);
  const uint32_t saved=rd(ctl)&~DONE;
  if((saved&2u)||!quiet()){
    r.err=1; // Existing operation, leave the estimator untouched.
    r.restored=true;
  }else{
    wr(ctl,saved|1u);
    const uint32_t base=(rd(ctl)&0x7ffa0001u)|1u|(modeBit<<18)|((width-1u)<<2);
    wr(ctl,base);
    if(!waitLevel(false,tick()) || (rd(ctl)&~DONE)!=base)r.err=2;
    if(!r.err){
      volatile uint32_t *dst=ram.raw;
      const uint32_t start=tick();
      for(;r.n<count;++r.n){
        const uint32_t t=tick();
        wr(ctl,base|2u);
        if(!waitLevel(true,t)){r.err=3;break;}
        const uint32_t i=rd(sumI),q=rd(sumQ);
        wr(ctl,base);
        *dst++=i;*dst++=q;
        if(!waitLevel(false,t)){r.err=4;break;}
        if(tick()-start>320000u){r.err=5;break;}
      }
      r.cycles=tick()-start;
    }
    wr(ctl,base);
    bool stopped=waitLevel(false,tick());
    wr(ctl,saved);
    r.restored=stopped && (rd(ctl)&~DONE)==saved;
  }
  wr(MAC,mac);
  r.restored=r.restored && rd(MAC)==mac && quiet();
  xt_wsr_ps(ps);
  // Exclude the variation and nonzero checks from the timing.
  for(unsigned j=0;j<r.n;++j){
    unsigned k=2*j;
    const uint32_t i=ram.raw[k],q=ram.raw[k+1];
    r.nonzero+=bool(i|q);
    if(k)r.changes+=i!=ram.raw[k-2]||q!=ram.raw[k-1];
  }
  return r;
}
} // namespace estbench
static void estimator(){
  if(active||ESP.getCpuFreqMHz()!=160||!canCapture()){
    Serial.println(F("ERR EST BUSY"));return;
  }
  bool ok=receiver(38)&&nominal()&&quiet();
  if(ok)Serial.println(F("OK EST ch=38 cpu=160 pairs=256"));
  for(unsigned m=0;m<2&&ok;++m)for(unsigned w=4;w<=32&&ok;w*=2){
    Serial.flush();
    const auto r=estbench::sample(m,w);
    if(!r.restored)safe=false;
    ok=safe&&!r.err&&r.n==estbench::count&&r.cycles&&quiet();
    const unsigned rate=ok?unsigned(uint64_t(r.n)*160000000u/r.cycles):0;
    Serial.printf_P(PSTR("EST mode=%u width=%u n=%u ticks=%u pairs_s=%u changes=%u nonzero=%u err=%u restored=%u\n"),
        m,w,r.n,r.cycles,rate,r.changes,r.nonzero,r.err,r.restored);
    yield();
  }
  bool off=releaseRadio();
  Serial.println(ok&&off?"OK ESTEND":"ERR EST");
  status();
}
