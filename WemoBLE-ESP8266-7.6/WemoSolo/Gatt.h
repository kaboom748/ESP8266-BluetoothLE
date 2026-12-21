// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <stdint.h>
#include "Profile.h"

// Single-link ATT server, MTU 23. The profile survives connections. The CCCDs,
// pending updates and confirmations belong only to the current unbonded link.
namespace v7 {
namespace gatt {
constexpr unsigned mtu = 23;
constexpr unsigned get(const uint8_t *p) { return p[0] | (unsigned(p[1]) << 8); }
constexpr void put(uint8_t *p, unsigned v) {
    p[0] = uint8_t(v); p[1] = uint8_t(v >> 8);
}
constexpr unsigned copy(uint8_t *to, const uint8_t *from, unsigned len) {
    for (unsigned i=0; i<len; ++i) to[i] = from[i];
    return len;
}
constexpr bool equal(const uint8_t *a, const uint8_t *b, unsigned len) {
    for (unsigned i=0; i<len; ++i) if (a[i] != b[i]) return false;
    return true;
}
constexpr unsigned width(const uint8_t *uuid) {
    for (unsigned i=2; i<16; ++i) if (uuid[i]) return 16;
    return 2;
}
constexpr bool matches(unsigned type, const uint8_t *id, unsigned len) {
    if (len == 2) return get(id) == type;
    const uint8_t base[] = {
        0xfb,0x34,0x9b,0x5f,0x80,0x00,0x00,0x80,0x00,0x10,0x00,0x00
    };
    return len == 16 && equal(id,base,12) && get(id+12) == type && !get(id+14);
}
constexpr unsigned error(uint8_t *out, uint8_t op, unsigned h, uint8_t reason) {
    if (op & 0x40) return 0; // Commands never have a response.
    out[0]=1; out[1]=op; put(out+2,h); out[4]=reason;
    return 5;
}

// One scratch byte per handle, built on demand. 1..5 are GAP service, name
// and appearance. 6 is the GATT service. The high nibble encodes the kind
// and the low nibble is an index into the validated, service-sorted profile.
enum Kind : uint8_t { Service=0x10, Declaration=0x20, Value=0x30, Config=0x40, Description=0x50 };
static_assert(profile::MaxServices<=16 && profile::MaxChars<=16, "ATT index width");
struct Layout {
    uint8_t code[7 + profile::MaxServices + 4*profile::MaxChars]{};
    unsigned last=6;

    constexpr explicit Layout(const profile::Profile &p) {
        unsigned i=0;
        for (unsigned s=0; s<p.ns; ++s) {
            code[++last]=Service+s;
            while (i<p.nc && p.items[i].service==s) {
                code[++last]=Declaration+i;
                code[++last]=Value+i;
                if (p.items[i].props & 0x30) code[++last]=Config+i;
                if (width(p.items[i].uuid)==16) code[++last]=Description+i;
                ++i;
            }
        }
    }
    constexpr unsigned index(unsigned h) const { return code[h] & 15; }
    constexpr unsigned kind(unsigned h) const { return code[h] & 0xf0; }
    constexpr unsigned end(unsigned h) const {
        if (h==1) return 5;
        if (kind(h)==Service)
            while (h<last && kind(h+1)!=Service) ++h;
        return h;
    }
    constexpr unsigned type(const profile::Profile &p, unsigned h) const {
        if (h==1 || h==6 || kind(h)==Service) return 0x2800;
        if (h==3) return 0x2a00;
        if (h==5) return 0x2a01;
        if (kind(h)==Config) return 0x2902;
        if (kind(h)==Description) return 0x2901;
        if (kind(h)!=Value) return 0x2803;
        const uint8_t *uuid=p.items[index(h)].uuid;
        return width(uuid)==2 ? get(uuid) : 0; // zero denotes a 128-bit type
    }
    constexpr bool readable(const profile::Profile &p, unsigned h) const {
        return kind(h)!=Value || (p.items[index(h)].props & 2);
    }
};

struct Database {
    profile::Profile *cfg=&profile::active;
    uint16_t pending=0, dirty=0;
    uint8_t cccd[profile::MaxChars]{};
    uint8_t lastRead=0, lastWrite=0; // one-based slots for direct access counters
    uint8_t cursor=0;

    // The local producer may update read-only sensor characteristics. A BLE
    // client must also pass the property check in the write request handler.
    constexpr bool set(unsigned i, const uint8_t *data, unsigned n, bool remote=false) {
        if (i>=cfg->nc || !data || !n || n>20) return false;
        auto &item=cfg->items[i];
        if (!profile::validValue(item,data,n)) return false;
        if (n!=item.len || !equal(item.bytes,data,n)) {
            item.len=uint8_t(copy(item.bytes,data,n));
            for (unsigned j=n; j<sizeof(item.bytes); ++j) item.bytes[j]=0;
            if (cccd[i]) pending |= uint16_t(1u<<i);
            if (remote) dirty |= uint16_t(1u<<i);
        }
        if (remote) lastWrite=uint8_t(i+1);
        return true;
    }

    constexpr unsigned value(const Layout &map, unsigned h, uint8_t *v) const {
        const auto &p=*cfg;
        if (h==1 || h==6) { put(v,h==1 ? 0x1800 : 0x1801); return 2; }
        if (h==3) {
            unsigned n=0;
            while (n<sizeof(p.name) && p.name[n]) { v[n]=uint8_t(p.name[n]); ++n; }
            return n;
        }
        if (h==5) { put(v,0); return 2; }
        if (h==2 || h==4) { v[0]=2; put(v+1,h+1); put(v+3,h==2?0x2a00:0x2a01); return 5; }
        const unsigned i=map.index(h);
        if (map.kind(h)==Service) {
            const uint8_t *uuid=p.services[i].uuid;
            return copy(v,uuid,width(uuid));
        }
        if (map.kind(h)==Config) { put(v,cccd[i]); return 2; }
        const auto &item=p.items[i];
        if (map.kind(h)==Description) {
            unsigned n=0;
            while (n<sizeof(item.label) && item.label[n]) {v[n]=uint8_t(item.label[n]);++n;}
            return n;
        }
        if (map.kind(h)==Value) return copy(v,item.bytes,item.len);
        v[0]=item.props;
        put(v+1,h+1);
        return 3+copy(v+3,item.uuid,width(item.uuid));
    }

    constexpr unsigned process(const uint8_t *p, unsigned n, uint8_t *out) {
        lastRead=lastWrite=0;
        if (!n || !p || !out) return 0;
        const uint8_t op=p[0];
        if (n>mtu) return error(out,op,0,0x04);
        const unsigned start=n>=3 ? get(p+1) : 0;
        const Layout map(*cfg);
        uint8_t v[20]={};
        switch (op) {
        case 0x02: // Exchange MTU
            if (n!=3) return error(out,op,0,0x04);
            out[0]=0x03; put(out+1,mtu); return 3;
        case 0x0a: // Read
        case 0x0c: { // Read Blob
            if (n!=(op==0x0a ? 3u : 5u)) return error(out,op,0,0x04);
            if (!start || start>map.last) return error(out,op,start,0x01);
            if (!map.readable(*cfg,start)) return error(out,op,start,0x02);
            const unsigned len=value(map,start,v);
            const unsigned offset=op==0x0c ? get(p+3) : 0;
            if (offset>len) return error(out,op,start,0x07);
            if (op==0x0c && map.kind(start)!=Value) return error(out,op,start,0x0b);
            if (map.kind(start)==Value) lastRead=uint8_t(map.index(start)+1);
            out[0]=op+1;
            return 1+copy(out+1,v+offset,len-offset);
        }
        case 0x0e: { // Read Multiple, validate all handles even when reply is full.
            if (n<5 || !(n&1)) return error(out,op,0,0x04);
            unsigned used=1; out[0]=0x0f;
            for (unsigned j=1; j<n; j+=2) {
                const unsigned h=get(p+j);
                if (!h || h>map.last) return error(out,op,h,0x01);
                if (!map.readable(*cfg,h)) return error(out,op,h,0x02);
                const unsigned len=value(map,h,v);
                used+=copy(out+used,v,len<mtu-used ? len : mtu-used);
            }
            return used;
        }
        case 0x12: // Write Request
        case 0x52: { // Write Command
            if (n<3) return error(out,op,0,0x04);
            if (!start || start>map.last) return error(out,op,start,0x01);
            const unsigned i=map.index(start);
            if (map.kind(start)==Config) {
                if (n!=5) return error(out,op,start,0x0d);
                const unsigned mode=get(p+3)&3u;
                // Accept exactly one supported subscription per CCCD.
                if (mode==3 || (mode & ~(cfg->items[i].props>>4)))
                    return error(out,op,start,0xfd);
                if (mode!=cccd[i]) pending &= uint16_t(~(1u<<i));
                cccd[i]=uint8_t(mode);
            } else if (map.kind(start)==Value) {
                const unsigned required=op==0x12 ? 8 : 4;
                if (!(cfg->items[i].props & required)) return error(out,op,start,0x03);
                if (!set(i,p+3,n-3,true)) return error(out,op,start,0x0d);
            } else return error(out,op,start,0x03);
            if (op==0x52) return 0;
            out[0]=0x13;
            return 1;
        }
        case 0x04: // Find Information
        case 0x06: // Find By Type Value
        case 0x08: // Read By Type
        case 0x10: // Read By Group Type
            if (op==0x04 ? n!=5 : op==0x06 ? n<7 : (n!=7 && n!=21))
                return error(out,op,0,0x04);
            break;
        default:
            if ((op&0x40) || ((op&1u) && op<=0x23) || op==0x1e) return 0;
            return error(out,op,0,0x06);
        }

        const unsigned end=get(p+3);
        if (!start || start>end) return error(out,op,start,0x01);
        if (op==0x10 && !matches(0x2800,p+5,n-5) && !matches(0x2801,p+5,n-5))
            return error(out,op,start,0x10);
        unsigned used=op==0x06 ? 1 : 2, record=0;
        out[0]=op+1;
        for (unsigned h=start; h<=map.last && h<=end; ++h) {
            const unsigned type=map.type(*cfg,h);
            unsigned len=0;
            if (op==0x04) {
                if (type) { put(v,type); len=2; }
                else len=copy(v,cfg->items[map.index(h)].uuid,16);
            } else {
                const unsigned queryLen=op==0x06 ? 2 : n-5;
                if (type ? !matches(type,p+5,queryLen)
                         : !(queryLen==16 && equal(cfg->items[map.index(h)].uuid,p+5,16))) continue;
                if (!map.readable(*cfg,h)) {
                    if (!record) return error(out,op,h,0x02);
                    break;
                }
                len=value(map,h,v);
                if (op==0x06) {
                    const bool same=len==n-7 && equal(v,p+7,len);
                    if (!same && !(type==0x2800 && len==2 && matches(get(v),p+7,n-7))) continue;
                    len=0;
                }
                if (op==0x08 && len>mtu-4) len=mtu-4;
            }
            const bool group=op==0x06 || op==0x10;
            const unsigned item=(group ? 4 : 2)+len;
            // Discovery stops before the first different UUID/value width.
            if (used+item>mtu || (record && record!=item)) break;
            record=item;
            put(out+used,h); used+=2;
            if (group) { put(out+used,map.end(h)); used+=2; }
            used+=copy(out+used,v,len);
        }
        if (!record) return error(out,op,start,0x0a);
        if (op==0x04) out[1]=record==4 ? 1 : 2;
        else if (op!=0x06) out[1]=uint8_t(record);
        return used;
    }
};
} // namespace gatt
} // namespace v7
