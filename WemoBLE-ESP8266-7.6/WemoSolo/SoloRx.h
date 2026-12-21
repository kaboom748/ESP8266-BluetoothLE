// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <stdint.h>

// One disarmed ESP8266 E20 capture. 8192 I10/Q10 words, +1 MHz IF,
// inverted Q. Both input rates give 4 soft samples per LE 1M symbol.
// Decode only complete ADV_NONCONN_IND packets. There is no sender filter,
// fragment stitching, bit correction or retry against the CRC.
namespace SoloRx {
struct Result {
    uint8_t len,pdu[39],addr[6];
    char name[32];
    unsigned startQ,endQ; // preamble start and exclusive packet end, 0.25 us
    uint8_t errors,fault;
    int sync;
};
// fault: 0 OK, 1 invalid input, 2 weak sync, 3 bad access, 4 bad header,
// 5 truncated packet, 6 CRC mismatch. No data published before CRC success.
constexpr unsigned samples(unsigned samplesPerUs) {
    return samplesPerUs==40 ? 819 : samplesPerUs==20 ? 1638 : 0;
}
namespace detail {

constexpr uint32_t AA=0x8e89bed6;
constexpr int sx(uint32_t v) { return int32_t(v<<22)>>22; }
struct Front {
    int fi[4],fq[4],prevI[2],prevQ[2];
    int x,y;
    template<unsigned K,unsigned D,class T>
    inline __attribute__((always_inline)) int8_t next(const T *p) {
        // Three short taps before decimation. Rotate exactly at Fs/4.
        const uint32_t a=p[D/5], b=p[D/2], c=p[D*4/5];
        const int i=sx(a)+sx(b)+sx(c);
        const int q=-(sx(a>>10)+sx(b>>10)+sx(c>>10));
        const int re=K==0 ? i : K==1 ? q : K==2 ? -i : -q;
        const int im=K==0 ? q : K==1 ? -i : K==2 ? -q : i;
        // One-symbol rectangular low pass with a null at the original DC.
        x+=re-fi[K]; y+=im-fq[K];
        fi[K]=re; fq[K]=im;
        const int u=prevI[K&1], v=prevQ[K&1];
        prevI[K&1]=x; prevQ[K&1]=y;
        // 0.5 us FM discriminator. Bound each vote independently so an
        // unrelated high-level transient cannot dominate sync acquisition.
        const int cross=u*y-v*x, dot=u*x+v*y;
        const unsigned scale=unsigned(__builtin_abs(cross)+__builtin_abs(dot))|64u;
        return int8_t(cross>>(25-__builtin_clz(scale)));
    }
};
template<unsigned D,class T>
inline void discriminate(const T *p,int8_t *d) {
    constexpr unsigned n=8192/D;
    Front f{};
    unsigned j=0;
    for (; j+3<n; j+=4,p+=4*D) {
        d[j]  =f.next<0,D>(p);      d[j+1]=f.next<1,D>(p+D);
        d[j+2]=f.next<2,D>(p+2*D);  d[j+3]=f.next<3,D>(p+3*D);
    }
    if (j<n) d[j]=f.next<0,D>(p);
    if (j+1<n) d[j+1]=f.next<1,D>(p+D);
    if (j+2<n) d[j+2]=f.next<2,D>(p+2*D);
}

// A trigger can clip the preamble. In that mode skip all eight bits,
// giving a balanced 40-bit template (AA and first header byte).
// A public address changes just one header bit.
template<unsigned K,unsigned Skip=0>
inline __attribute__((always_inline)) int sync(const int8_t *p) {
    constexpr uint64_t word=(uint64_t(0x42)<<40)|(uint64_t(AA)<<8)|0xaa;
    if constexpr(K==Skip) return 0;
    else return sync<K-1,Skip>(p) + (((word>>(K-1))&1u) ? p[(K-1)*4] : -p[(K-1)*4]);
}


inline int soft(const int8_t *x,unsigned j,unsigned n) {
    if (j+1<n) return x[j-1]+2*x[j]+x[j+1];
    // At the last symbol a centered FIR can extend one or two soft
    // samples beyond the window. Use the final measured discriminator.
    return j<n ? x[n-2]+3*x[n-1] : 4*x[n-1];
}
inline uint8_t octet(const int8_t *d,unsigned first,unsigned n,int bias,unsigned &w) {
    unsigned value=0;
    for (unsigned b=0;b<8;++b,first+=4) {
        const unsigned bit=soft(d,first,n)>bias;
        value|=(bit^(w&1u))<<b;
        w=(w>>1)^((w&1u)?0x44u:0u);
    }
    return uint8_t(value);
}
inline uint32_t crc24(const uint8_t *p,unsigned n) {
    uint32_t r=0xaaaaaau;
    for(unsigned j=0;j<n;++j) {
        r^=p[j];
        for(unsigned k=0;k<8;++k) r=(r>>1)^((r&1u)?0xda6000u:0u);
    }
    return r;
}
inline void publish(Result &r,const uint8_t *p,unsigned n) {
    r.len=p[1];
    for(unsigned j=0;j<n;++j) r.pdu[j]=p[j];
    for(unsigned j=0;j<6;++j) r.addr[j]=p[j+2];
    for(unsigned j=8;j<n;) {
        const unsigned size=p[j];
        if (!size || j+size>=n) break;
        if (p[j+1]==8 || p[j+1]==9) {
            for(unsigned k=1;k<size;++k) r.name[k-1]=char(p[j+1+k]);
            r.name[size-1]=0;
            if (p[j+1]==9) break;
        }
        j+=1+size;
    }
}
template<unsigned Skip>
inline bool acquire(const int8_t *d,unsigned n,unsigned lo,unsigned hi,
                    Result &out,int &bias) {
    unsigned first=lo;
    int prev=sync<48,Skip>(d+lo-1),cur=sync<48,Skip>(d+lo),best=0;
    for(unsigned j=lo;j<=hi;++j) {
        const int next=sync<48,Skip>(d+j+1);
        const int score=prev+2*cur+next;
        if(score>best) {first=j;best=score;}
        prev=cur;cur=next;
    }
    out.startQ=first-4;
    out.sync=best/4;
    out.fault=2;
    if(out.sync<620) {out.errors=32;return false;}
    // AA 0x8E89BED6 has 18 ones and 14 zeroes. A complete preamble
    // contributes another four of each only in conventional mode.
    constexpr uint64_t known=(uint64_t(AA)<<8)|0xaa;
    constexpr int ones=Skip==8?18:22, zeroes=Skip==8?14:18;
    static_assert(__builtin_popcount(AA)==18,"Advertising AA bit count");
    int high=0,low=0;
    for (unsigned k=Skip;k<40;++k) {
        const int y=soft(d,first+4*k,n);
        if((known>>k)&1u) high+=y; else low+=y;
    }
    bias=(high/ones+low/zeroes)/2;
    unsigned preambleErrors=0;
    for(unsigned k=Skip;k<8;++k)
        preambleErrors+=unsigned(soft(d,first+4*k,n)>bias) ^ (k&1u);
    out.errors=0;
    for(unsigned k=0;k<32;++k) {
        const unsigned j=first+32+4*k;
        const bool erased=Skip==8 && !(d[j-1] || d[j] || d[j+1]);
        out.errors+=erased || (unsigned(soft(d,j,n)>bias)!=((AA>>k)&1u));
    }
    out.fault=3;
    return !out.errors && preambleErrors<=2;
}
} // namespace detail

inline bool decodeSoft(const int8_t *d,unsigned n,unsigned ch,Result &out) {
    using namespace detail;
    out=Result{};
    out.fault=1;
    if (!d || n<512 || n>2000 || ch<37 || ch>39) return false;
    int bias=0;
    if(n==1670) {
        // 32 blank soft ticks followed by 1638 measurements at 4 MS/s.
        // The AA always begins in measured time, including startQ==0.
        // Search the early 12 us first. Only an acquisition failure
        // permits a later peak. Never revisit timing after the AA locks.
        for(unsigned k=0;k<32;++k) if(d[k])return false;
        if(!acquire<8>(d,n,4,84,out,bias)) {
            const int score=out.sync;
            const unsigned start=out.startQ;
            const uint8_t errors=out.errors,reason=out.fault;
            if(!acquire<8>(d,n,85,n-508,out,bias)) {
                if(score>=out.sync) {
                    out.sync=score;out.startQ=start;out.errors=errors;out.fault=reason;
                }
                return false;
            }
        }
    } else if(!acquire<0>(d,n,4,n-508,out,bias)) return false;
    // A 16-byte packet includes a header, an address and no AD data.
    // Discriminator index j refers to raw time j-2. At the center of
    // the first bit, j equals preamble start + 4.
    const unsigned first=out.startQ+4;
    unsigned w=0x40u|ch;
    uint8_t p[42]={};
    p[0]=octet(d,first+160,n,bias,w);
    p[1]=octet(d,first+192,n,bias,w);
    out.fault=4;
    if((p[0]&0xbfu)!=2 || p[1]<6 || p[1]>37) return false;
    out.endQ=out.startQ+32u*(10u+p[1]);
    out.fault=5;
    if(out.endQ>n) return false;
    const unsigned count=2u+p[1];
    for(unsigned j=2;j<count+3;++j)
        p[j]=octet(d,first+160+32*j,n,bias,w);
    out.fault=6;
    const uint32_t crc=crc24(p,count);
    for(unsigned j=0;j<3;++j)
        if(p[count+j]!=uint8_t(crc>>(8*j))) return false;
    publish(out,p,count);
    out.fault=0;
    return true;
}

inline bool decode(const volatile uint32_t *raw,unsigned samplesPerUs,
                   unsigned ch,Result &out,int8_t *soft) {
    if (!raw || !soft || !samples(samplesPerUs)) {
        out=Result{};out.fault=1;return false;
    }
    if (samplesPerUs==40) detail::discriminate<10>(raw,soft);
    else detail::discriminate<5>(raw,soft);
    return decodeSoft(soft,samples(samplesPerUs),ch,out);
}
} // namespace SoloRx

