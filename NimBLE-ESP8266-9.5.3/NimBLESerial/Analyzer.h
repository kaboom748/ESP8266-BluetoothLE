// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// Included inside bridge86 after the serial integer parsers. All capture
// work is passive. Only aggregate channel statistics leave the board.
namespace analyzer95 {
#if WB90_CAPTURE && WB95_CAPTURE_TIMES
#define WB95_RF 1
struct Channel {
    uint64_t energy;
    uint32_t good, bad;
    unsigned mean() const { return good ? unsigned(energy / good) : 0; }
};
static Channel rows[3];
static uint32_t startUs, limitUs, reportedUs;
static bool active() { return limitUs != 0; }
static void drain() {
    wb90_frame_t f;
    while (wb90_capture_read(&f)) {
        if (f.channel < 37 || f.channel > 39) continue;
        auto& ch = rows[f.channel - 37];
        if (f.crc_ok) {
            ++ch.good;
            ch.energy += f.energy;
        } else ++ch.bad;
    }
}
static void report(uint32_t elapsed) {
    // Cumulative snapshots let the next status repair a missing UART line.
    OUT("RFSTAT ms=%u drops=%u c37=%u,%u,%u,%u c38=%u,%u,%u,%u c39=%u,%u,%u,%u",
        unsigned(elapsed / 1000u), unsigned(wb90_capture_drops()),
        unsigned(wb95_capture_us(37)), unsigned(rows[0].good), unsigned(rows[0].bad), rows[0].mean(),
        unsigned(wb95_capture_us(38)), unsigned(rows[1].good), unsigned(rows[1].bad), rows[1].mean(),
        unsigned(wb95_capture_us(39)), unsigned(rows[2].good), unsigned(rows[2].bad), rows[2].mean());
    reportedUs = elapsed;
}
static void finish(const char* why) {
    drain();
    wb90_capture_stop();
    limitUs = 0;
    report(uint32_t(wb90_capture_micros() - startUs));
    OUT("RFEND reason=%s", why);
}
static void stop() {
    if (active()) finish("stop");
    OUT("OK STOP");
}
static void start(const char* params) {
    unsigned seconds;
    if (!singleNumber(params,seconds) || seconds < 3 || seconds > 300) { OUT("ERR RF"); return; }
    if (!wb90_capture_start(0,true)) { OUT("ERR CAPTURE"); return; }
    startUs = wb90_capture_micros();
    limitUs = seconds * 1000000u;
    reportedUs = 0;
    memset(rows,0,sizeof(rows));
    OUT("OK RF seconds=%u",seconds);
}
static void poll() {
    if (!active()) return;
    const uint32_t elapsed = wb90_capture_micros() - startUs;
    if (!wb90_capture_active() || elapsed >= limitUs) {
        finish(wb90_capture_active() ? "timeout" : "radio");
        OUT("OK END");
        return;
    }
    drain();
    // A final snapshot follows STOP, timeout or radio error. Avoid two long
    // serial lines at the very end of a survey.
    if (elapsed - reportedUs >= 1000000u && limitUs - elapsed > 100000u) report(elapsed);
}
#else
#define WB95_RF 0
static bool active() { return false; }
static void poll() {}
static void stop() { OUT("OK STOP"); }
static void start(const char*) { OUT("ERR UNSUPPORTED"); }
#endif
} // namespace analyzer95
