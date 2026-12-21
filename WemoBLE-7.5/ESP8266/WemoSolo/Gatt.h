// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <stdint.h>

// ATT server for a single LE link, fixed MTU 23. All UUIDs are in wire order.
// 1 GAP, 2/3 name, 4/5 appearance, 6 GATT (static database),
// 7 custom service, 8/9 read + write + write command + notify + indicate,
// 10 Client Characteristic Configuration Descriptor, per unbonded link.
namespace v7 {
namespace gatt {
constexpr unsigned mtu = 23, last = 10;
constexpr uint8_t name[] = {'W','E','M','O','8','2','6','6'};
constexpr uint8_t service[] = {
    0x01,0xd6,0x2c,0x05,0x83,0xdc,0xe9,0x91,
    0x54,0x4a,0xaf,0x35,0x01,0x00,0x56,0x82
};
constexpr uint8_t characteristic[] = {
    0x01,0xd6,0x2c,0x05,0x83,0xdc,0xe9,0x91,
    0x54,0x4a,0xaf,0x35,0x02,0x00,0x56,0x82
};
constexpr uint16_t types[] = {
    0, 0x2800, 0x2803, 0x2a00, 0x2803, 0x2a01, 0x2800, 0x2800, 0x2803, 0, 0x2902
};

constexpr unsigned get(const uint8_t *p) { return p[0] | (unsigned(p[1]) << 8); }
constexpr void put(uint8_t *p, unsigned v) {
    p[0] = uint8_t(v);
    p[1] = uint8_t(v >> 8);
}
constexpr unsigned copy(uint8_t *to, const uint8_t *from, unsigned len) {
    for (unsigned i = 0; i < len; ++i) to[i] = from[i];
    return len;
}
constexpr bool equal(const uint8_t *a, const uint8_t *b, unsigned len) {
    for (unsigned i = 0; i < len; ++i) if (a[i] != b[i]) return false;
    return true;
}
constexpr uint8_t base[] = {
    0xfb,0x34,0x9b,0x5f,0x80,0x00,0x00,0x80,0x00,0x10,0x00,0x00
};
constexpr bool matches(unsigned type, const uint8_t *id, unsigned len) {
    if (!type) return len == 16 && equal(id, characteristic, 16);
    if (len == 2) return get(id) == type;
    return len == 16 && equal(id, base, 12) && get(id+12) == type && !get(id+14);
}
constexpr unsigned endHandle(unsigned h) {
    return h == 1 ? 5 : h == 7 ? last : h;
}
constexpr unsigned error(uint8_t *out, uint8_t op, unsigned h, uint8_t reason) {
    if (op & 0x40) return 0; // Commands never have a response, even on error.
    out[0] = 1; out[1] = op; put(out+2, h); out[4] = reason;
    return 5;
}

struct Database {
    uint8_t bytes[20] = {'W','E','M','O','8','2','6','6'};
    unsigned length = sizeof(name);
    uint8_t cccd = 0;
    bool changed = false;

    // Materialize exactly one attribute into a caller-owned 20-byte buffer.
    constexpr unsigned value(unsigned h, uint8_t *v) const {
        switch (h) {
        case 1: put(v, 0x1800); return 2;
        case 3: return copy(v, name, sizeof(name));
        case 5: put(v, 0); return 2;
        case 6: put(v, 0x1801); return 2;
        case 7: return copy(v, service, 16);
        case 9: return copy(v, bytes, length);
        case 10: put(v, cccd); return 2;
        default: // Characteristic declaration
            v[0] = h == 8 ? 0x3e : 0x02;
            put(v+1, h+1);
            if (h == 8) return 3 + copy(v+3, characteristic, 16);
            put(v+3, types[h+1]);
            return 5;
        }
    }

    constexpr unsigned process(const uint8_t *p, unsigned n, uint8_t *out) {
        changed = false;
        if (!n || !p || !out) return 0;
        const uint8_t op = p[0];
        if (n > mtu) return error(out, op, 0, 0x04);
        const unsigned start = n >= 3 ? get(p+1) : 0;
        uint8_t v[20] = {};
        switch (op) {
        case 0x02: // Exchange MTU
            if (n != 3) return error(out, op, 0, 0x04);
            out[0] = 0x03; put(out+1, mtu); return 3;
        case 0x0a: // Read
        case 0x0c: { // Read Blob
            if (n != (op == 0x0a ? 3u : 5u)) return error(out, op, 0, 0x04);
            if (!start || start > last) return error(out, op, start, 0x01);
            const unsigned len = value(start, v);
            const unsigned offset = op == 0x0c ? get(p+3) : 0;
            if (offset > len) return error(out, op, start, 0x07);
            if (op == 0x0c && start != 9) return error(out, op, start, 0x0b);
            out[0] = op+1;
            return 1 + copy(out+1, v+offset, len-offset);
        }
        case 0x12: // Write Request
        case 0x52: // Write Command
            if (n < 3) return error(out, op, 0, 0x04);
            if (!start || start > last) return error(out, op, start, 0x01);
            if (start == 10) {
                if (n != 5) return error(out, op, start, 0x0d);
                // Core Vol 3 G 3.3.3.3. Only one subscription type at a time.
                // Ignore RFU bits on input, clear them for every readback.
                const unsigned mode = get(p+3) & 3u;
                if (mode == 3) return error(out, op, start, 0xfd);
                cccd = uint8_t(mode);
            } else if (start == 9) {
                if (n == 3 || n-3 > sizeof(bytes)) return error(out, op, start, 0x0d);
                changed = n-3 != length || !equal(bytes, p+3, length);
                if (changed) length = copy(bytes, p+3, n-3);
            } else return error(out, op, start, 0x03);
            if (op == 0x52) return 0;
            out[0] = 0x13;
            return 1;
        case 0x04: // Find Information
        case 0x06: // Find By Type Value
        case 0x08: // Read By Type
        case 0x10: // Read By Group Type
            if (op == 0x04 ? n != 5 : op == 0x06 ? n < 7 : (n != 7 && n != 21))
                return error(out, op, 0, 0x04);
            break;
        default:
            // Ignore defined response opcodes, value events and commands.
            // Unknown requests, including odd RFU opcodes, get error 0x06.
            if ((op & 0x40) || ((op & 1u) && op <= 0x23) || op == 0x1e) return 0;
            return error(out, op, 0, 0x06);
        }

        const unsigned end = get(p+3);
        if (!start || start > end) return error(out, op, start, 0x01);
        if (op == 0x10 && !matches(0x2800,p+5,n-5) && !matches(0x2801,p+5,n-5))
            return error(out, op, start, 0x10);
        const unsigned header = op == 0x06 ? 1 : 2;
        unsigned used = header, width = 0;
        out[0] = op+1;
        for (unsigned h = start; h <= last && h <= end; ++h) {
            unsigned len = 0;
            if (op == 0x04) {
                if (types[h]) { put(v, types[h]); len = 2; }
                else len = copy(v, characteristic, 16);
            } else if (op == 0x06) {
                if (!types[h] || types[h] != get(p+5)) continue;
                if (value(h,v) != n-7 || !equal(v,p+7,n-7)) continue;
            } else {
                if (!matches(types[h],p+5,n-5)) continue;
                len = value(h,v);
                if (op == 0x08 && len > mtu-4) len = mtu-4;
            }
            const bool group = op == 0x06 || op == 0x10;
            const unsigned item = (group ? 4 : 2) + len;
            // Responses can only contain whole records of a common width.
            if (used+item > mtu || (width && width != item)) break;
            width = item;
            put(out+used, h); used += 2;
            if (group) { put(out+used, endHandle(h)); used += 2; }
            used += copy(out+used,v,len);
        }
        if (!width) return error(out, op, start, 0x0a);
        if (op == 0x04) out[1] = width == 4 ? 1 : 2;
        else if (op != 0x06) out[1] = uint8_t(width);
        return used;
    }
};
} // namespace gatt

// Input and output may overlap. Value persists until the next write or reset.
static inline unsigned att(const uint8_t *in, unsigned n, uint8_t *out) {
    static gatt::Database database;
    if (!out) return 0;
    uint8_t reply[gatt::mtu];
    const unsigned size = database.process(in, n, reply);
    return gatt::copy(out, reply, size);
}
} // namespace v7
