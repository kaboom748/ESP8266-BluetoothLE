// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <stdint.h>
#include <stddef.h>

// BLE LE 1M legacy, legacy advertising and scan response.
// Prepare the complete waveform before starting the timed PBUS loop.
// Tested against Core v6.3, Vol 6, Part C, section 4.2.1 (channel 38).
namespace BleWave {
constexpr unsigned MAX_AIR=47;
constexpr unsigned AIR_BYTES = 29, AIR_BITS = 8 * AIR_BYTES;
// Transmitted least-significant octet first. Set a distinct static random
// address for each production device. The default is a lab address only.
constexpr uint8_t ADDRESS[6] = {0x01,0xef,0xbe,0x66,0x82,0xc2};
constexpr uint8_t NAME[8] = {'W','E','M','O','8','2','6','6'};

namespace detail {
// Reflected CRC-24/BLE, bit-reversed advertising seed 0x555555.
// Bytes throughout the interface are in radio order, bit 0 sent first.
constexpr uint32_t crc24(const uint8_t *p, unsigned len) {
    uint32_t r = 0xaaaaaau;
    for (unsigned n=0; n<len; ++n)
        for (unsigned b=0; b<8; ++b)
            r = (r>>1) ^ (((r ^ (p[n]>>b))&1u) ? 0xda6000u : 0u);
    return r;
}
constexpr void IRAM_ATTR whiten(uint8_t *p, unsigned len, uint8_t channel) {
    unsigned r = channel | 0x40u;
    for (unsigned n=0; n<len; ++n)
        for (unsigned b=0; b<8; ++b) {
            p[n] ^= uint8_t((r&1u)<<b);
            r = (r>>1) ^ ((r&1u) ? 0x44u : 0u);
        }
}

// Integrate a rectangular NRZ symbol convolved with the BT=0.5 Gaussian.
// Sigma = sqrt(ln 2)/pi symbols. A rising unit edge at t=0 contributes
// max(t,0) + R(abs(t)), where R(x) = sigma*phi(x/sigma)-x*Q(x/sigma).
// phi and Q denote the normal density and upper tail. Tabulate R in Q16
// at 25 ns spacing. Beyond 1 us, R rounds to zero. No exp() in the loop.
constexpr uint16_t Edge[41] = {
  6929,6140,5413,4747,4139,3589,3095,2652,2260,1913,1610,1346,1118,923,
  757,616,498,400,319,253,199,155,120,92,71,54,40,30,
  22,16,12,9,6,4,3,2,2,1,1,0,0
};
constexpr int IRAM_ATTR correction(int ns) {
    const unsigned j = unsigned(ns)/25u;
    const unsigned f = unsigned(ns)%25u;
    return ns>=1000 ? 0 : int((Edge[j]*(25u-f)+Edge[j+1]*f+12u)/25u);
}
constexpr int IRAM_ATTR bitSign(const uint8_t *packet, unsigned bit) {
    return (packet[bit>>3] & (1u<<(bit&7u))) ? 1 : -1;
}
// One cursor per axis. Previous and next symbols extend the first and
// last level at the edges of the packet. h=0.5 gives 1/4 turn per symbol.
struct Cursor {
    unsigned k = 0;
    int total = 0;
    constexpr uint32_t IRAM_ATTR phase(const uint8_t *p, int ns, unsigned bits=AIR_BITS) {
        while (ns >= int(k+1)*1000 && k+1<bits) {
            total += bitSign(p,k);
            ++k;
        }
        const int x = ns - int(k)*1000;
        const int now = bitSign(p,k);
        int sum = total*65536 + now*((x*65536 + 500)/1000);
        if (k) sum += (now-bitSign(p,k-1))*correction(x);
        if (k+1<bits) sum += (bitSign(p,k+1)-now)*correction(1000-x);
        return uint32_t(sum)<<14;
    }
};
// Quarter-wave Q15, round to the nearest 1/1024 turn.
constexpr uint16_t Sine[257] = {
  0,201,402,603,804,1005,1206,1407,1608,1809,2009,2210,2410,2611,
  2811,3012,3212,3412,3612,3811,4011,4210,4410,4609,4808,5007,5205,5404,
  5602,5800,5998,6195,6393,6590,6786,6983,7179,7375,7571,7767,7962,8157,
  8351,8545,8739,8933,9126,9319,9512,9704,9896,10087,10278,10469,10659,10849,
  11039,11228,11417,11605,11793,11980,12167,12353,12539,12725,12910,13094,13279,13462,
  13645,13828,14010,14191,14372,14553,14732,14912,15090,15269,15446,15623,15800,15976,
  16151,16325,16499,16673,16846,17018,17189,17360,17530,17700,17869,18037,18204,18371,
  18537,18703,18868,19032,19195,19357,19519,19680,19841,20000,20159,20317,20475,20631,
  20787,20942,21096,21250,21403,21554,21705,21856,22005,22154,22301,22448,22594,22739,
  22884,23027,23170,23311,23452,23592,23731,23870,24007,24143,24279,24413,24547,24680,
  24811,24942,25072,25201,25329,25456,25582,25708,25832,25955,26077,26198,26319,26438,
  26556,26674,26790,26905,27019,27133,27245,27356,27466,27575,27683,27790,27896,28001,
  28105,28208,28310,28411,28510,28609,28706,28803,28898,28992,29085,29177,29268,29358,
  29447,29534,29621,29706,29791,29874,29956,30037,30117,30195,30273,30349,30424,30498,
  30571,30643,30714,30783,30852,30919,30985,31050,31113,31176,31237,31297,31356,31414,
  31470,31526,31580,31633,31685,31736,31785,31833,31880,31926,31971,32014,32057,32098,
  32137,32176,32213,32250,32285,32318,32351,32382,32412,32441,32469,32495,32521,32545,
  32567,32589,32609,32628,32646,32663,32678,32692,32705,32717,32728,32737,32745,32752,
  32757,32761,32765,32766,32767
};
constexpr int IRAM_ATTR sine(uint32_t phase, int amplitude) {
    const unsigned k = (phase+(1u<<21))>>22;
    const unsigned x = k&255u;
    const int magnitude = (amplitude*Sine[(k&256u) ? 256u-x : x]+16384)>>15;
    return (k&512u) ? -magnitude : magnitude;
}
} // namespace detail

constexpr bool packet(uint8_t channel, uint8_t *out, const uint8_t *ad=nullptr, unsigned len=13, uint8_t header=0x42) {
    if (!out || len>31 || (!ad && len!=13) || channel<37 || channel>39) return false;
    out[0]=0xaa;
    out[1]=0xd6; out[2]=0xbe; out[3]=0x89; out[4]=0x8e;
    if(header!=0x40&&header!=0x42&&header!=0x46&&header!=0x44)return false;
    out[5]=header; out[6]=uint8_t(6+len); // TxAdd=1, NONCONN / SCAN_IND / SCAN_RSP
    for (unsigned i=0; i<6; ++i) out[7+i]=ADDRESS[i];
    if(ad) {
      for(unsigned j=0;j<len;++j)out[13+j]=ad[j];
    } else {
      out[13]=2; out[14]=1; out[15]=4; // Flags, BR/EDR not supported
      out[16]=9; out[17]=9; // Complete Local Name
      for (unsigned i=0; i<8; ++i) out[18+i]=NAME[i];
    }
    const uint32_t crc = detail::crc24(out+5,8+len);
    for (unsigned i=0; i<3; ++i) out[13+len+i]=uint8_t(crc>>(8*i));
    detail::whiten(out+5,11+len,channel);
    return true;
}

// sink(index, i, q) takes signed values in [-amplitude,+amplitude].
// I = cos, Q = sin. Logical 1 gives positive frequency. When Q latches
// later than I, supply that positive delay in ns to evaluate Q later.
// The caller supplies the calibrated DAC offsets and RF polarity.
template<class Sink>
constexpr size_t generate(uint8_t channel, uint32_t rateHz, int32_t offsetHz,
                          int32_t qSkewNs, int amplitude, Sink sink,
                          const uint8_t *ad=nullptr, unsigned len=13, uint8_t header=0x42) {
    uint8_t bytes[MAX_AIR] = {};
    if (!packet(channel,bytes,ad,len,header) || amplitude<1 || amplitude>32767 ||
        (rateHz!=2000000 && rateHz!=2500000 && rateHz!=4000000) ||
        offsetHz<=-int32_t(rateHz/2)+250000 || offsetHz>=int32_t(rateHz/2)-250000)
        return 0;
    const int period = int(1000000000u/rateHz);
    if (qSkewNs <= -period || qSkewNs >= period) return 0;
    const unsigned bits = 8*(16+len);
    const unsigned count = bits*1000u/unsigned(period);
    const int64_t scaled = int64_t(offsetHz)*4294967296LL;
    const uint32_t step = uint32_t(scaled/rateHz);
    const uint32_t shift = uint32_t(scaled*qSkewNs/1000000000LL);
    detail::Cursor ci{}, cq{};
    uint32_t carrier = 0;
    for (unsigned n=0; n<count; ++n) {
        const int t = int(n)*period+period/2;
        const uint32_t i = ci.phase(bytes,t,bits)+carrier+0x40000000u;
        const uint32_t q = cq.phase(bytes,t+qSkewNs,bits)+carrier+shift;
        sink(n,detail::sine(i,amplitude),detail::sine(q,amplitude));
        carrier += step;
    }
    return count;
}
} // namespace BleWave

