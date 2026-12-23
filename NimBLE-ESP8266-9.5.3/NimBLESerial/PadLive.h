// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// Included inside server86::hid91. A serial frame describes the complete
// gamepad state. Acknowledgements mean queued by NimBLE, not received by the
// central. The existing gamepad report map and GATT handles stay unchanged.
namespace pad951 {
constexpr uint32_t watchdogMs=550;
constexpr uint8_t neutral[7]={0,0,8,0,0,0,0};
struct Frame {
    uint8_t seq;
    uint8_t value[7];
    uint8_t check;
};
static_assert(sizeof(Frame)==9,"PAD serial frame");
struct Session {
    Frame last, next;
    bool acked, waiting, held, paced, requested, expired, forceRelease;
    uint32_t lastUs, lastFresh, enqueued, lastRetry;
    uint32_t reports, duplicates, keepalives, invalid, busyCount, failsafes, refreshes;
};
static Session live{};
static bool active(){return live.waiting || live.held;}
static bool centered(const Frame& f){return !memcmp(f.value,neutral,sizeof(neutral));}
static void cancel(){
    live.waiting=live.held=live.paced=live.forceRelease=false;
    // Invalidate the state, but remember its ID so a delayed retry cannot
    // press a button again after the safety release.
    live.expired=true;
}
static void stats(){
    OUT("PADSTAT interval=%u requested=%u held=%u pending=%u reports=%u keepalive=%u duplicate=%u rejected=%u busy=%u safe=%u refresh=%u",
        padInterval(),live.requested,live.held,live.waiting,unsigned(live.reports),unsigned(live.keepalives),
        unsigned(live.duplicates),unsigned(live.invalid),unsigned(live.busyCount),unsigned(live.failsafes),unsigned(live.refreshes));
}
static void fast(){
    if (kind!=Kind::Gamepad || !ready() || live.requested || padInterval()<=16) {
        OUT("ERR PAD INTERVAL");return;
    }
    if (active() || releasing) {OUT("ERR PAD BUSY");return;}
    live.requested=true;
    NimBLEDevice::getServer()->updateConnParams(handle(),12,16,0,400);
    OUT("OK PAD FAST");
}
static void ack(const Frame& f){
    live.last=f;
    live.acked=true;
    live.expired=false;
    live.held=!centered(f);
    live.lastFresh=millis();
    live.waiting=false;
    OUT("PAD OK %02X",unsigned(f.seq));
}
static void reject(uint8_t seq){
    ++live.invalid;
    OUT("PAD ERR %02X",unsigned(seq));
}
static void busyReply(uint8_t seq){
    ++live.busyCount;
    OUT("PAD BUSY %02X",unsigned(seq));
}
static void flushOne(){
    if (!live.waiting) return;
    const uint32_t now=millis();
    // Do not put expired motion in the controller even when the link stalls.
    if (!ready() || now-live.enqueued>=watchdogMs) {
        live.waiting=false;
        reject(live.next.seq);
        return;
    }
    // There is one radio exchange per connection event. Pace on the actual
    // negotiated interval and defer the ACK until a real slot is available.
    const uint32_t spacing=padInterval()*1250u;
    if (live.paced && uint32_t(micros()-live.lastUs)<spacing) return;
    if (!send(live.next.value)) {
        live.waiting=false;
        busyReply(live.next.seq);
        return;
    }
    live.lastUs=micros();
    live.paced=true;
    if (live.held && !memcmp(live.last.value,live.next.value,7)) ++live.refreshes;
    ++live.reports;
    ack(live.next);
}
static void command(const char* text){
    Frame f{};
    if (unhex(text,reinterpret_cast<uint8_t*>(&f),sizeof(f))!=int(sizeof(f))) {
        reject(f.seq);return;
    }
    uint8_t check=0xa5^f.seq;
    for(uint8_t byte:f.value)check^=byte;
    if (check!=f.check || f.value[2]>8 || memchr(f.value+3,0x80,4) ||
        kind!=Kind::Gamepad || !ready()) {reject(f.seq);return;}
    if (live.forceRelease) {busyReply(f.seq);return;}
    if (live.acked && live.last.seq==f.seq) {
        if (live.expired || memcmp(live.last.value,f.value,7)) {reject(f.seq);return;}
        ++live.duplicates;
        OUT("PAD OK %02X",unsigned(f.seq));
        return;
    }
    if (live.waiting) {
        if (!memcmp(&live.next,&f,sizeof(f)))return; // Existing ACK still pending.
        if (!centered(f)) {busyReply(f.seq);return;}
        live.waiting=false; // A safety release supersedes unsent motion.
    }
    if (releasing && !centered(f)) {busyReply(f.seq);return;}
    if (!releasing && live.acked && !live.expired && !memcmp(live.last.value,f.value,7)) {
        ++live.keepalives;
        // Resend the current absolute state on a fresh hold heartbeat. This
        // lets a newly focused reader see the hold. Never synthesize a
        // release/press, replay a serial retry or generate a hold on our own.
        if (!live.held || uint32_t(micros()-live.lastUs)<100000u) {
            ack(f);return;
        }
    }
    live.next=f;
    live.enqueued=millis();
    live.waiting=true;
    flushOne();
}
static void poll(){
    if (!active()) return;
    const uint32_t now=millis();
    if (live.held && (live.forceRelease || now-live.lastFresh>=watchdogMs || !ready())) {
        // If the host briefly suspends, release before accepting any new
        // motion after resume, even if the heartbeat has not expired yet.
        live.forceRelease=true;
        live.waiting=false;
        if (now-live.lastRetry<10)return;
        live.lastRetry=now;
        if (release()) {
            cancel();
            ++live.failsafes;
            OUT("PAD SAFE");
        } else if (now-live.lastFresh>=1000 && connected()) {
            // A suspended/unsubscribed host cannot be sent a safe report.
            // End the link instead of resuming it with a button held.
            stopping=NimBLEDevice::getServer()->disconnect(handle());
        }
        return;
    }
    flushOne();
}
} // namespace pad951
