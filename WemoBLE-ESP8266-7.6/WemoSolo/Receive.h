// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// LE 1M, legacy intervals in units of 1.25 ms. No operating system state.
// Address detection updates timing. Only a CRC-valid PDU feeds supervision.
namespace timing74 {
constexpr unsigned scaPpm(unsigned code){
 return code==0?500:code==1?250:code==2?150:code==3?100:
        code==4?75:code==5?50:code==6?30:20;
}
struct Clock {
 unsigned silent=0,age=0;
 bool heard=false;
 constexpr void elapse(unsigned units){silent+=units;age+=units;}
 constexpr void instant(unsigned delay){age+=delay;silent=0;}
 constexpr void observe(bool address,bool valid){
   if(address){heard=true;age=0;if(valid)silent=0;}
 }
 constexpr bool expired(unsigned ev,unsigned timeout) const {
   return heard?silent>=8u*timeout:ev>=6;
 }
 constexpr unsigned widen(unsigned ppm) const {
   // Local 500 ppm is a conservative design assumption, not a calibration.
   // 16 us for instantaneous clock deviations plus accumulated uncertainty.
   return 16u+(age*(500u+ppm)+799u)/800u;
 }
};
constexpr unsigned pivot(unsigned sample){
 return sample<64?64:sample>360?360:((sample+4u)&~7u);
}
// Grid shared by acquisition and tracking. All 49 positions are reachable.
// Start near the previous trigger offset to meet the turn-around deadline.
constexpr unsigned begin(unsigned center,unsigned pass){
 return pass==0?center-32:((pass==1)==(center>=208))?32:center+56;
}
constexpr unsigned end(unsigned center,unsigned pass){
 return pass==0?center+48:((pass==1)==(center>=208))?center-40:416;
}
constexpr int average16(int sum){return (sum+8)>>4;}
constexpr unsigned noise32(unsigned power,int i,int q,int x,int y){
 return (power - 2u*(unsigned(i)*x+unsigned(q)*y)
         +16u*(unsigned(x)*x+unsigned(y)*y))*2u;
}
constexpr unsigned weakThreshold(unsigned ref){
 unsigned limit=ref*4+44;
 return limit<1100?limit:1100;
}
// Only the first six events can use the acquisition profile. A regular
// interval update, channel update or later burst of losses cannot enable it.
constexpr unsigned trial(unsigned event,unsigned answered){
 return answered||event>=6 ? 0u : (event<3 ? 1u : 2u);
}
constexpr unsigned openingThreshold(unsigned ref,unsigned profile){
 if(profile<2)return weakThreshold(ref);
 unsigned limit=ref*3+32;
 return limit<1100?limit:1100;
}
// A truncated header can suggest a recording duration for another attempt.
// It must never supply data or alter the link / acknowledgement state.
constexpr unsigned guardUs(unsigned phase,unsigned len){
 return phase==3&&len&&len<=27 ? 89+len*8 : 76;
}
constexpr unsigned tailThreshold(unsigned ref,unsigned power){
 unsigned tail=power>2500u?ref*5u+450u:ref*3u+36u;
 if(power<2501u&&tail<power/5u)tail=power/5u;
 return tail>power/2u?power/2u:tail;
}
}
