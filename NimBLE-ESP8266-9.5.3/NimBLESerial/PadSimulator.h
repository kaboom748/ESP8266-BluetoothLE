// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// Included inside server86::hid91. The same gamepad report and GATT
// characteristic are used for manual and simulated input. No host timers
// are involved in motion, only a short, renewable serial lease.
namespace sim953 {
constexpr uint32_t prepMs=3000, stepMs=1200, activeMs=960, leaseMs=5500;
enum class Phase : uint8_t { Off, Running, Releasing };
struct State {
    Phase phase;
    uint8_t step;
    bool neutral;
    uint32_t since, ping, tick, lastTx, lastTry;
};
static State sim{};
static bool active() { return sim.phase!=Phase::Off; }
static void reset() { sim={}; }
static void status() {
    if (sim.phase==Phase::Running) OUT("PADSIM RUN %u",unsigned(sim.step));
    else if (active()) OUT("PADSIM STOPPING");
    else OUT("PADSIM OFF");
}
// One direction at a time. Leave the final 240 ms of every step centered.
static void report(uint8_t step,uint32_t ms,uint8_t* data) {
    memcpy(data,pad951::neutral,7);
    if (!step || step>32 || ms>=activeMs) return;
    if (step<=16) {
        const unsigned bit=step-1;
        data[bit/8]=uint8_t(1u<<(bit%8));
    } else if (step<=24) {
        const unsigned side=step-17;
        const unsigned ramp=ms<240 ? ms : (ms>720 ? activeMs-ms : 240u);
        const int magnitude=int((127u*ramp+120u)/240u);
        data[3+side/2]=uint8_t(side&1 ? -magnitude : magnitude);
    } else data[2]=step-25;
}
static bool tryRelease() {
    sim.lastTry=millis();
    if (!release()) {
        if (sim.lastTry-sim.since>=1000 && connected() && !stopping)
            stopping=NimBLEDevice::getServer()->disconnect(handle());
        return false;
    }
    pad951::cancel();
    reset();
    status();
    return true;
}
static void stop() {
    if (sim.phase!=Phase::Running) {status();return;}
    // Latch the stop before attempting the final notification. A delayed
    // keepalive can neither restart the sequence nor extend a release.
    sim.phase=Phase::Releasing;
    sim.since=millis();
    if (!tryRelease()) status();
}
static void command(const char* op) {
    if (!strcmp_P(op,PSTR("STOP"))) {stop();return;}
    if (!strcmp_P(op,PSTR("PING"))) {
        if (sim.phase==Phase::Running) {
            const auto now=millis();
            if (now-sim.ping>=leaseMs || !ready()) {stop();return;}
            sim.ping=now;
        }
        status();return;
    }
    if (strcmp_P(op,PSTR("START")) || kind!=Kind::Gamepad || !ready() ||
        active() || releasing || pad951::active() || !release()) {
        OUT("PADSIM ERR");return;
    }
    pad951::cancel();
    reset();
    sim.phase=Phase::Running;
    sim.neutral=true;
    sim.since=sim.ping=sim.lastTx=millis();
    status();
}
static void poll() {
    const uint32_t now=millis();
    if (sim.phase==Phase::Releasing) {
        if (now-sim.lastTry>=15) tryRelease();
        return;
    }
    if (sim.phase!=Phase::Running || now-sim.tick<5) return;
    sim.tick=now;
    if (now-sim.ping>=leaseMs || !ready()) {stop();return;}
    uint32_t elapsed=now-sim.since;
    if (sim.neutral && elapsed>=(sim.step?stepMs:prepMs)) {
        sim.step=sim.step==32?1:sim.step+1;
        sim.since=now;
        elapsed=0;
        status();
    }
    if (!sim.step) return;
    const bool center=elapsed>=activeMs;
    if (center && sim.neutral) return;
    const bool axis=sim.step>=17 && sim.step<=24;
    const unsigned interval=(padInterval()*5u+3u)/4u;
    const unsigned rate=center?0u:axis?40u:150u;
    if (now-sim.lastTx<(interval>rate?interval:rate)) return;
    uint8_t bytes[7];
    report(sim.step,elapsed,bytes);
    if (!send(bytes)) {
        if (now-sim.lastTx>=pad951::watchdogMs) stop();
        return;
    }
    sim.lastTx=now;
    sim.neutral=center;
}
} // namespace sim953
