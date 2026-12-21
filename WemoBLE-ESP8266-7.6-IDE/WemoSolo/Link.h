// SPDX-License-Identifier: GPL-3.0-or-later
// Lab peripheral, one unencrypted LE 1M link, one exchange per event.
#pragma once
#include <stdint.h>
#include "Gatt.h"

namespace v7 {
struct Link {
    uint8_t tx[29]{};
    unsigned txLen = 2;
    bool terminate = false;
    uint8_t reason = 0;
    unsigned countRx = 0, countDup = 0, countRetry = 0;
    unsigned countAtt = 0, countCtrl = 0, countBad = 0, countBusy = 0;
    unsigned countNotify = 0, countIndicate = 0, countConfirm = 0;
    bool accepted = false;
    gatt::Database db{};
    bool awaitingConfirm = false;

    // Each slot holds LLID and payload. SN and NESN are added by preview.
    // Keep the unacknowledged frame immutable, independently of queued data.
    struct Frame {
        uint8_t id = 1, len = 0, bytes[27]{};
    };
    Frame last{}, queued{};
    uint8_t rxWant = 0, lastSn = 0;
    bool outstanding = false, versionQueued = false;
    uint8_t fragment[27]{};
    unsigned used = 0;

    constexpr void reset() {
        // Keep the selected profile and its current values, not subscriptions.
        auto *selected = db.cfg;
        *this = Link{};
        db.cfg = selected;
        tx[0] = 1;
    }

    // Index for a fresh packet which acknowledges our preceding transmission.
    constexpr unsigned expected() const {
        return (unsigned(rxWant) << 1) | (outstanding ? (lastSn ^ 1u) : 0u);
    }
    constexpr bool retry(unsigned i) const {
        return outstanding && ((i & 1u) == lastSn);
    }
    constexpr bool busy(unsigned i) const {
        return retry(i) && queued.len != 0;
    }
    constexpr bool fresh(unsigned i) const {
        return ((i >> 1) & 1u) == rxWant && !busy(i);
    }

    // Before the event, call preview(i) for i=0..3 and cache each waveform.
    // After a CRC-valid reception select index (rx[0] >> 2) & 3. Do not commit
    // a frame if no waveform was sent. MD stays clear (one exchange per event).
    constexpr void preview(unsigned i) {
        const Frame &f = retry(i) ? last : queued;
        const unsigned sn = outstanding ? (i & 1u) : 0u;
        const unsigned nesn = rxWant ^ unsigned(fresh(i));
        tx[0] = uint8_t(f.id | (nesn << 2) | (sn << 3));
        tx[1] = f.len;
        for (unsigned k=0; k<f.len; ++k) tx[2+k] = f.bytes[k];
        txLen = 2u + f.len;
    }
    constexpr void prepare() { preview(expected()); }

    constexpr void control(const uint8_t *p, unsigned n) {
        if (!n) { ++countBad; return; }
        ++countCtrl;
        uint8_t *d = queued.bytes;
        switch (p[0]) {
        case 0x00: case 0x01: return; // deferred at Instant by the connection scheduler
        case 0x02: // LL_TERMINATE_IND, already acknowledged by this event
            if (n != 2) break;
            terminate = true;
            reason = p[1];
            return;
        case 0x08: // LL_FEATURE_REQ: no optional features negotiated
            if (n != 9) break;
            queued.id = 3;
            queued.len = 9;
            d[0] = 0x09;
            for (unsigned k=1; k<9; ++k) d[k] = 0;
            return;
        case 0x0c: // LL_VERSION_IND: baseline 4.0, test company 0xffff, rev 7
            if (n != 6) break;
            if (!versionQueued) {
                queued.id = 3;
                queued.len = 6;
                d[0] = 0x0c; d[1] = 0x06; d[2] = d[3] = 0xff;
                d[4] = 7; d[5] = 0;
                versionQueued = true;
            }
            return;
        case 0x12: // LL_PING_REQ
            if (n != 1) break;
            queued.id = 3; queued.len = 1; d[0] = 0x13;
            return;
        case 0x07: case 0x09: case 0x0d: case 0x11: case 0x13:
        case 0x15: case 0x17: // responses never trigger response loops
            return;
        }
        // LL_UNKNOWN_RSP for unsupported requests (including DLE, PHY, ENC).
        // Absent DLE, both directions retain their default 27 octets / 328 us.
        queued.id = 3; queued.len = 2; d[0] = 0x07; d[1] = p[0];
    }

    constexpr void stage(unsigned cid, unsigned n) {
        queued.id = 2;
        queued.len = uint8_t(4+n);
        gatt::put(queued.bytes, n);
        gatt::put(queued.bytes+2, cid);
    }

    // Coalesce by characteristic. Responses and immutable LL retries take
    // precedence. Round-robin service avoids starvation under constant writes.
    // Outstanding indications block new indications but not notifications.
    constexpr void publish() {
        if (terminate || queued.len || !db.pending) return;
        const auto &p = *db.cfg;
        for (unsigned j=0; j<p.nc; ++j) {
            const unsigned i=db.cursor;
            if (++db.cursor >= p.nc) db.cursor=0;
            if (!(db.pending & (1u<<i)) || !db.cccd[i] ||
                (db.cccd[i]==2 && awaitingConfirm)) continue;
            const auto &item=p.items[i];
            const gatt::Layout map(p);
            for (unsigned h=9; h<=map.last; ++h) {
                if (map.code[h]!=gatt::Value+i) continue;
                uint8_t *d=queued.bytes+4;
                d[0]=db.cccd[i]==1 ? 0x1b : 0x1d;
                gatt::put(d+1,h);
                gatt::copy(d+3,item.bytes,item.len);
                stage(4,3+item.len);
                db.pending &= uint16_t(~(1u<<i));
                return;
            }
        }
    }

    constexpr void signaling(const uint8_t *p, unsigned n) {
        // LE signaling, Vol 3 A 4.1. No dynamic channels on this peripheral.
        if (n < 4 || !p[1] || gatt::get(p+2) != n-4) { ++countBad; return; }
        switch (p[0]) {
        case 0x01: case 0x07: case 0x13: case 0x15: case 0x18: case 0x1a:
            return; // Unsolicited responses do not trigger another response.
        }
        uint8_t *d = queued.bytes+4;
        d[0] = 0x01;
        d[1] = p[1];
        if (p[0] == 0x06 && n == 8) {
            gatt::put(d+2, 6);
            gatt::put(d+4, 2); // Invalid CID in disconnection request.
            gatt::copy(d+6, p+4, 4);
            stage(5, 10);
        } else {
            gatt::put(d+2, 2);
            gatt::put(d+4, 0); // Command not understood.
            stage(5, 6);
        }
    }

    constexpr void data(unsigned id, const uint8_t *p, unsigned n) {
        if (id == 1 && !n) return; // Empty PDU, even during reassembly
        if (id == 2) {
            if (used) ++countBad;
            used = 0;
        } else if (!used) {
            ++countBad;
            return;
        }
        if (!n || n > sizeof(fragment)-used) { used = 0; ++countBad; return; }
        for (unsigned k=0; k<n; ++k) fragment[used++] = p[k];
        if (used < 4) return;
        const unsigned len = fragment[0] | (unsigned(fragment[1]) << 8);
        const unsigned cid = fragment[2] | (unsigned(fragment[3]) << 8);
        if (len > 23 || used > 4+len) { used = 0; ++countBad; return; }
        if (used < 4+len) return;
        used = 0;
        if (!len) return;
        const uint8_t *msg = fragment+4;
        if (cid == 5) { signaling(msg, len); return; }
        if (cid == 6 && msg[0] == 1) {
            // SMP Pairing Failed. This lab server does not support pairing.
            queued.bytes[4] = 5;
            queued.bytes[5] = len == 7 ? 5 : 0x0a;
            stage(6, 2);
            return;
        }
        if (cid != 4) return;
        ++countAtt;
        if (msg[0] == 0x1e) {
            if (len == 1 && awaitingConfirm) {
                awaitingConfirm = false;
                ++countConfirm;
            }
            return;
        }
        const unsigned out = db.process(msg, len, queued.bytes+4);
        if (out > 23) { ++countBad; return; }
        if (out) stage(4, out);
    }

    // Commit once, AFTER the chosen waveform was sent. tx remains the exact
    // transmitted PDU for logging. A new reply will appear in the next preview.
    constexpr void incoming(const uint8_t *pdu, unsigned n) {
        db.lastRead=db.lastWrite=0;
        accepted = false;
        if (!pdu || n < 2 || n > 29 || pdu[1] != n-2 || !(pdu[0]&3u)) {
            ++countBad;
            return;
        }
        const unsigned i = (pdu[0] >> 2) & 3u;
        const bool again = retry(i);
        const bool duplicate = (i >> 1) != rxWant;
        accepted = fresh(i);
        preview(i);
        ++countRx;
        if (again) {
            ++countRetry;
        } else {
            last = queued;
            queued.id = 1;
            queued.len = 0;
            lastSn = (tx[0] >> 3) & 1u;
            outstanding = true;
        }
        if (duplicate) ++countDup;
        else if (!accepted) ++countBusy;
        else {
            rxWant ^= 1u;
            const unsigned id = pdu[0] & 3u;
            if (id == 3) control(pdu+2,n-2);
            else data(id,pdu+2,n-2);
        }
        // Count only the first actual transmission, never speculative
        // previews, duplicate receipts, or retransmissions of the same SN.
        if (!again && last.id == 2 && last.len >= 7 && last.bytes[2] == 4) {
            if (last.bytes[4] == 0x1b) ++countNotify;
            if (last.bytes[4] == 0x1d) {
                ++countIndicate;
                awaitingConfirm = true;
            }
        }
        publish();
    }
};
} // namespace v7
