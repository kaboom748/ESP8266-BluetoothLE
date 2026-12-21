// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <stdint.h>

namespace v72 {

// Core Vol 6, Part B, 4.5.1-3 and 5.1.1. Baseline connection intervals,
// no subrating or CIS. Window and period units 1.25 ms, timeout units 10 ms.
constexpr bool validTiming(unsigned win, unsigned offset, unsigned period,
                           unsigned latency, unsigned timeout) {
    return period >= 6u && period <= 3200u &&
           win >= 1u && win <= 8u && win < period && offset <= period &&
           latency <= 499u && timeout >= 10u && timeout <= 3200u &&
           4UL * timeout > (latency + 1UL) * period;
}

// Receiver rules, Vol 6 B 2.3.3.1 and 4.5.8, Vol 1 E 2.4.1.
// Ignore bits 37..39 only after the CRC has been checked on the wire data.
constexpr bool validMap(const uint8_t* map) {
    if (!map) return false;
    bool seen = false;
    for (unsigned i = 0; i < 5; ++i) {
        const unsigned bits = map[i] & (i == 4 ? 0x1fu : 0xffu);
        if (bits) {
            if (seen || (bits & (bits - 1u))) return true;
            seen = true;
        }
    }
    return false;
}

struct Schedule {
    struct Timing {
        bool active;
        uint16_t instant;
        unsigned win, offset, period, latency, timeout;
    } timing{};

    struct Channels {
        bool active;
        uint16_t instant;
        uint8_t map[5];
    } channels{};

    // Core Vol 6 B 5.5.1. A delta of 32767 is already in the past.
    // The central's suggested six-event lead is not a receiver minimum.
    static constexpr bool past(uint16_t instant, unsigned event) {
        return uint16_t(instant - event) >= 32767u;
    }

    // Call only on new LL Control PDUs, after CRC and SN checks. Consume
    // a slot at its instant, then clear its active flag in the event loop.
    constexpr bool queue(const uint8_t* payload, unsigned n, unsigned event) {
        return parse(payload, n, event, false);
    }

    // First reception at the instant can occur after retransmissions. Apply
    // immediately using this event's anchor, without adding WinOffset.
    constexpr bool queueNow(const uint8_t* payload, unsigned n, unsigned event) {
        return parse(payload, n, event, true);
    }

private:
    static constexpr uint16_t le16(const uint8_t* p) {
        return uint16_t(unsigned(p[0]) | (unsigned(p[1]) << 8));
    }

    constexpr bool parse(const uint8_t* p, unsigned n, unsigned event, bool now) {
        if (!p || (n != 12 && n != 8)) return false;
        const uint16_t instant = le16(p + n - 2);
        if (past(instant, event) || (instant == uint16_t(event)) != now)
            return false;

        if (p[0] == 0x00 && n == 12 && !timing.active) {
            const Timing next{true, instant, p[1], le16(p + 2),
                              le16(p + 4), le16(p + 6), le16(p + 8)};
            if (!validTiming(next.win, next.offset, next.period,
                             next.latency, next.timeout)) return false;
            timing = next;
            return true;
        }
        if (p[0] == 0x01 && n == 8 && !channels.active && validMap(p + 1)) {
            channels = Channels{true, instant,
                               {p[1], p[2], p[3], p[4], uint8_t(p[5] & 0x1f)}};
            return true;
        }
        return false;
    }
};
} // namespace v72
