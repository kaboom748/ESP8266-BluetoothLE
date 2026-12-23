// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <atomic>
#include <NimBLEHIDDevice.h>

// Public NimBLE-Arduino 2.x server and legacy broadcaster. All GATT database
// changes, advertising calls and serial output are driven from loop().
namespace server86 {
using v7::profile::MaxChars;
using v7::profile::MaxServices;
using v7::profile::active;

enum class Mode : uint8_t { Idle, Phone, Auto, Gatt, Beacon, Scannable, Hid };
static Mode mode = Mode::Idle;
static NimBLECharacteristic* values[MaxChars]{};
static uint8_t serviceCount;
static uint16_t pending;
static bool stopping;
static uint32_t started, duration, lastReport, lastPush;
static unsigned restartCount, sentNotify, sentIndicate;
static std::atomic<unsigned> nRead{0}, nWrite{0}, nConfirm{0}, nSubscribe{0};
static std::atomic<uint16_t> conn{0xffff}, period{0}, negotiated{23};
static std::atomic<uint8_t> cccd[MaxChars]{};
static std::atomic<bool> opened{false}, ended{false};
static std::atomic<int> reason{0};

// One producer in NimBLE callbacks, one consumer in loop(). No pointers to
// temporary GATT values survive the callback. Queue entries are at most 22 B.
struct Change { uint8_t index, len, bytes[20]; };
static Change writesIn[4];
static std::atomic<uint8_t> head{0}, tail{0};
static std::atomic<unsigned> dropped{0};
static unsigned lost;

static bool busy() { return mode != Mode::Idle; }
static bool connected() { return conn.load() != 0xffff; }
static uint16_t handle() { return conn.load(); }
static uint16_t mtu() { return connected() ? negotiated.load() : NimBLEDevice::getMTU(); }
static bool casting() { return mode == Mode::Beacon || mode == Mode::Scannable; }
static const char* role() {
    return !busy() ? "IDLE" : casting() ? "BCAST" : mode == Mode::Hid ? "HID" : mode == Mode::Gatt ? "GATT" : "PHONE";
}
static unsigned reads() { return nRead.load(); }
static unsigned writes() { return nWrite.load(); }
static unsigned notifications() { return sentNotify; }
static unsigned indications() { return sentIndicate; }
static unsigned confirmations() { return nConfirm.load(); }
static unsigned rearms() { return restartCount; }
static unsigned indexOf(NimBLECharacteristic* c) {
    for (unsigned i = 0; i < active.nc; ++i) if (values[i] == c) return i;
    return MaxChars;
}

class ServerCallbacks final : public NimBLEServerCallbacks {
    void onConnect(NimBLEServer* s, NimBLEConnInfo& info) override {
        if (connected() || ended.load()) {
            s->disconnect(info.getConnHandle());
            return;
        }
        for (auto& sub : cccd) sub.store(0);
        nRead.store(0);
        nWrite.store(0);
        nConfirm.store(0);
        nSubscribe.store(0);
        period.store(info.getConnInterval());
        negotiated.store(info.getMTU());
        conn.store(info.getConnHandle());
        opened.store(true);
    }
    void onDisconnect(NimBLEServer*, NimBLEConnInfo& info, int why) override {
        if (info.getConnHandle() != handle()) return;
        reason.store(why);
        conn.store(0xffff);
        ended.store(true);
    }
    void onMTUChange(uint16_t size, NimBLEConnInfo& info) override {
        if (info.getConnHandle() == handle()) negotiated.store(size);
    }
    void onConnParamsUpdate(NimBLEConnInfo& info) override {
        if (info.getConnHandle() == handle()) period.store(info.getConnInterval());
    }
    void onAuthenticationComplete(NimBLEConnInfo& info) override { security86::auth(info); }
    void onPassKeyEntry(NimBLEConnInfo& info) override { security86::input(info); }
    uint32_t onPassKeyDisplay() override { return security86::display(); }
    void onConfirmPassKey(NimBLEConnInfo& info, uint32_t number) override { security86::confirm(info, number); }
};
static ServerCallbacks callbacks;

class AttributeCallbacks final : public NimBLECharacteristicCallbacks {
    void onRead(NimBLECharacteristic*, NimBLEConnInfo& info) override {
        if (info.getConnHandle() == handle()) nRead.store(nRead.load() + 1);
    }
    void onWrite(NimBLECharacteristic* c, NimBLEConnInfo& info) override {
        if (info.getConnHandle() != handle()) return;
        const unsigned i = indexOf(c);
        if (i == MaxChars) return;
        const uint8_t h = head.load(), next = (h + 1) & 3;
        if (next == tail.load()) {
            dropped.store(dropped.load() + 1);
            return;
        }
        const auto value = c->getValue();
        Change& v = writesIn[h];
        v.index = i;
        v.len = value.size() <= sizeof(v.bytes) ? value.size() : 0;
        if (v.len) memcpy(v.bytes, value.data(), v.len);
        head.store(next);
    }
    void onSubscribe(NimBLECharacteristic* c, NimBLEConnInfo& info, uint16_t sub) override {
        if (info.getConnHandle() != handle()) return;
        const unsigned i = indexOf(c);
        if (i == MaxChars) return;
        cccd[i].store(sub & 3);
        nSubscribe.store(nSubscribe.load() + 1);
    }
    void onStatus(NimBLECharacteristic*, NimBLEConnInfo& info, int code) override {
        if (info.getConnHandle() == handle() && code == BLE_HS_EDONE)
            nConfirm.store(nConfirm.load() + 1);
    }
};
static AttributeCallbacks attributeCallbacks;

static NimBLEUUID uuid(const uint8_t* data) {
    const unsigned shortId = v7::profile::shortId(data);
    return shortId ? NimBLEUUID(uint16_t(shortId)) : NimBLEUUID(data, 16);
}

static uint16_t properties(unsigned flags) {
    uint16_t p = 0;
    if (flags & 2) p |= NIMBLE_PROPERTY::READ;
    if (flags & 4) p |= NIMBLE_PROPERTY::WRITE_NR;
    if (flags & 8) p |= NIMBLE_PROPERTY::WRITE;
    if (flags & 16) p |= NIMBLE_PROPERTY::NOTIFY;
    if (flags & 32) p |= NIMBLE_PROPERTY::INDICATE;
    if (secRequire) {
        if (flags & 2) p |= NIMBLE_PROPERTY::READ_ENC | (secMode ? NIMBLE_PROPERTY::READ_AUTHEN : 0);
        if (flags & 12) p |= NIMBLE_PROPERTY::WRITE_ENC | (secMode ? NIMBLE_PROPERTY::WRITE_AUTHEN : 0);
    }
    return p;
}

// Reuse a stopped server. To replace the database, tear down the host once
// while idle. A removeService()/start() loop in NimBLE-Arduino 2.6.1 keeps
// adding to the ATT pool sizes until the host is stopped.
static bool built = false;
static bool discard() {
    if (busy() || connected()) return false;
    if (!serviceCount) return true;
    const NimBLEAddress own = NimBLEDevice::getAddress();
    if (secFilter && !NimBLEDevice::whiteListRemove(filterTarget)) return false;
    if (!NimBLEDevice::deinit(true)) {
        if (secFilter) NimBLEDevice::whiteListAdd(filterTarget);
        ready86 = false;
        return false;
    }
    memset(values, 0, sizeof(values));
    serviceCount = 0;
    built = false;
    pending = 0;
    ready86 = NimBLEDevice::init(active.name)
        && (!customAddr || security86::setAddress86(own))
        && (!secFilter || NimBLEDevice::whiteListAdd(filterTarget))
        && NimBLEDevice::setMTU(preferredMtu);
    if (ready86) security86::configure();
    return ready86;
}

} // namespace server86
#include "Hid.h"
namespace server86 {
static bool build() {
    if (built) return true;
    if (!v7::profile::validate(active)) return false;
    if (!NimBLEDevice::setDeviceName(active.name)) return false;
    auto* server = NimBLEDevice::createServer();
    if (!server) return false;
    server->setCallbacks(&callbacks, false);
    server->advertiseOnDisconnect(false);
    for (unsigned k = 0; k < active.ns; ++k) {
        NimBLEService* s = server->createService(uuid(active.services[k].uuid));
        if (!s) return false;
        ++serviceCount;
        for (unsigned i = 0; i < active.nc; ++i) {
            const auto& item = active.items[i];
            if (item.service != k) continue;
            auto* c = s->createCharacteristic(uuid(item.uuid), properties(item.props), sizeof(item.bytes));
            if (!c) return false;
            values[i] = c;
            c->setCallbacks(&attributeCallbacks);
            c->setValue(item.bytes, item.len);
            if (c->getLength() != item.len) return false;
            // Custom characteristics expose a UTF-8 User Description. NimBLE
            // owns the Client Characteristic Configuration descriptor.
            if (!v7::profile::shortId(item.uuid)) {
                auto* desc = c->createDescriptor(NimBLEUUID(uint16_t(0x2901)), NIMBLE_PROPERTY::READ, sizeof(item.label));
                if (!desc) return false;
                desc->setValue(reinterpret_cast<const uint8_t*>(item.label), strnlen(item.label, sizeof(item.label)));
            }
        }
    }
    built = server->start();
    return built;
}

static void enqueue(unsigned i) {
    if (connected() && cccd[i].load()) pending |= uint16_t(1u << i);
}
// Called after a validated USB SET. The register ID is independent of its
// position in the profile and of the handles allocated by NimBLE.
static bool changed(unsigned id) {
    for (unsigned i = 0; i < active.nc; ++i) {
        const auto& v = active.items[i];
        if (v.id != id) continue;
        if (values[i]) {
            values[i]->setValue(v.bytes, v.len);
            if (values[i]->getLength() != v.len) return false;
            enqueue(i);
        }
        return true;
    }
    return false;
}
static void consumeWrites() {
    uint16_t restore = 0;
    while (tail.load() != head.load()) {
        const uint8_t pos = tail.load();
        Change& v = writesIn[pos];
        if (v.index==0xff) {
            char text[41];
            hexBytes(v.bytes,v.len,text);
            memset(v.bytes,0,sizeof(v.bytes));
            tail.store((pos + 1) & 3);
            nWrite.store(nWrite.load()+1);
            OUT("UART RX %s",text);
            continue;
        }
        auto& item = active.items[v.index];
        if (!v7::profile::validValue(item, v.bytes, v.len)) {
            // NimBLE calls onWrite after storing a value. Restore only once
            // the batch is drained so a later valid write isn't overwritten.
            restore |= uint16_t(1u << v.index);
            OUT("REJECTED %u INVALID_VALUE", item.id);
        } else {
            nWrite.store(nWrite.load() + 1);
            if (item.len != v.len || memcmp(item.bytes, v.bytes, v.len)) {
                item.len = v.len;
                memcpy(item.bytes, v.bytes, v.len);
                memset(item.bytes + v.len, 0, sizeof(item.bytes) - v.len);
                enqueue(v.index);
                char text[41];
                hexBytes(item.bytes, item.len, text);
                OUT("CHANGED %u %s", item.id, text);
            }
        }
        tail.store((pos + 1) & 3);
    }
    if (lost != dropped.load()) {
        lost = dropped.load();
        if (hid91::kind==hid91::Kind::Uart) OUT("UART DROP n=%u",lost);
        else {
            restore = 0xffff;
            OUT("REJECTED QUEUE drops=%u", lost);
        }
    }
    if (restore) for (unsigned i = 0; i < active.nc; ++i) {
        if (!(restore & (1u << i))) continue;
        const auto& v = active.items[i];
        values[i]->setValue(v.bytes, v.len);
    }
}
static void publish() {
    if (!pending || !connected() || millis() - lastPush < 30) return;
    lastPush = millis();
    auto* server = NimBLEDevice::getServer();
    const uint16_t h = handle();
    if (secRequire) {
        const auto info = server->getPeerInfoByHandle(h);
        if (!info.isEncrypted() || (secMode && !info.isAuthenticated())) return;
    }
    for (unsigned i = 0; i < active.nc; ++i) {
        if (!(pending & (1u << i))) continue;
        const unsigned sub = cccd[i].load();
        bool done = true;
        if (sub & 2) {
            done = values[i]->indicate(h);
            if (done) ++sentIndicate;
        } else if (sub & 1) {
            done = values[i]->notify(h);
            if (done) ++sentNotify;
        }
        if (done) pending &= uint16_t(~(1u << i));
        break;
    }
}

static uint8_t ad[31] = {2,1,4,9,9,'W','E','M','O','8','2','6','6'};
static uint8_t adLen = 13;
static NimBLEAddress scanner;
static bool temporaryFilter;

static bool selectPeer() {
    if (scanner.isNull()) return false;
    if (NimBLEDevice::getWhiteListCount())
        return NimBLEDevice::getWhiteListCount() == 1 && NimBLEDevice::onWhiteList(scanner);
    temporaryFilter = NimBLEDevice::whiteListAdd(scanner);
    return temporaryFilter;
}
static bool releasePeer() {
    if (!temporaryFilter) return true;
    if (!NimBLEDevice::whiteListRemove(scanner)) return false;
    temporaryFilter = false;
    return true;
}
static void showPayload() {
    char data[63];
    hexBytes(ad, adLen, data);
    OUT("OK DATA bytes=%u air_us=%u ad=%s", adLen, (16u + adLen) * 8u, data);
}

static bool phone(Mode m) {
    const bool directed = m == Mode::Auto && advDirected;
    auto* a = NimBLEDevice::getAdvertising();
    if (!a || !a->reset() || !build()) return false;
    if (!a->setConnectableMode(directed ? BLE_GAP_CONN_MODE_DIR : BLE_GAP_CONN_MODE_UND)) return false;
    a->setAdvertisingInterval((advMs * 8u + 2u) / 5u);
    const bool filter = secFilter || m == Mode::Gatt;
    a->setScanFilter(filter, filter);
    NimBLEAdvertisementData payload, response;
    if (!directed) {
        if (!payload.setFlags(6) || !payload.setName(active.name)) return false;
        unsigned shorts = 0;
        for (unsigned k = 0; k < active.ns; ++k) {
            const auto* id = active.services[k].uuid;
            if (v7::profile::shortId(id)) {
                if (!payload.addServiceUUID(uuid(id))) return false;
                ++shorts;
            }
        }
        if (!shorts && !payload.addServiceUUID(uuid(active.services[0].uuid))) return false;
        if (!response.setName(active.name)) return false;
    }
    // Replace both buffers, including after a previous custom scan response.
    a->enableScanResponse(!directed);
    if (!a->setAdvertisementData(payload) || !a->setScanResponseData(response)) return false;
    mode = m;
    started = millis();
    duration = m == Mode::Auto ? 300000u : 120000u;
    restartCount = 0;
    return a->start(0, directed ? &advTarget : nullptr);
}

static bool broadcast(bool scan, bool filtered, unsigned slots) {
    auto* a = NimBLEDevice::getAdvertising();
    if (!a || !a->reset()) return false;
    if (!a->setConnectableMode(BLE_GAP_CONN_MODE_NON) ||
        !a->setDiscoverableMode(scan ? BLE_GAP_DISC_MODE_GEN : BLE_GAP_DISC_MODE_NON)) return false;
    a->enableScanResponse(scan);
    a->setScanFilter(filtered, false);
    const unsigned interval = advMs >= 100 ? advMs : 100;
    a->setAdvertisingInterval((interval * 8u + 2u) / 5u);
    NimBLEAdvertisementData payload, response;
    if (scan) {
        const unsigned skip = adLen >= 3 && ad[0] == 2 && ad[1] == 1 ? 3 : 0;
        const uint8_t flags[] = {2, 1, skip ? ad[2] : uint8_t(4)};
        if (!payload.addData(flags, 3)) return false;
        if (adLen > skip && !response.addData(ad + skip, adLen - skip)) return false;
    } else if (adLen && !payload.addData(ad, adLen)) return false;
    if (!a->setAdvertisementData(payload) || !a->setScanResponseData(response)) return false;
    // Legacy NimBLE controls duration, but does not expose a TX event counter.
    mode = scan ? Mode::Scannable : Mode::Beacon;
    started = millis();
    duration = slots * interval;
    if (!a->start()) return false;
    if (scan) OUT("OK SCANADV ch=0 events=%u duration_ms=%u filter=%s", slots, duration, filtered ? "PEER" : "ANY");
    else OUT("OK READY ch=0 events=%u duration_ms=%u", slots, duration);
    return true;
}

static void clearState() {
    if (mode == Mode::Hid) hid91::finish();
    mode = Mode::Idle;
    stopping = false;
    pending = 0;
    if (!releasePeer()) OUT("ERR FILTER RESTORE");
}
static void stop() {
    if (mode==Mode::Hid && hid91::sim953::active()) hid91::sim953::stop();
    stopping = true;
    if (connected()) {
        if (!NimBLEDevice::getServer()->disconnect(handle())) {
            stopping = false;
            OUT("ERR DISCONNECT");
        }
        return;
    }
    if (ended.load()) return;
    if (!NimBLEDevice::stopAdvertising()) {
        stopping = false;
        OUT("ERR STOP");
        return;
    }
    if (connected() || ended.load()) return;
    clearState();
    OUT("OK STOP");
}
static void report() {
    const unsigned r = reads(), w = writes(), count = r + w + nSubscribe.load();
    // rx refers to public BLE events. Do not invent RF packet counts.
    OUT("DATA rx=%u att=%u r=%u w=%u mtu=%u", 1 + count, count, r, w, mtu());
    OUT("PUSH notify=%u indicate=%u confirm=%u", notifications(), indications(), confirmations());
}
static void poll() {
    if (!busy()) return;
    if (opened.load()) {
        opened.store(false);
        sentNotify = sentIndicate = 0;
        pending = 0;
        lastReport = millis();
        OUT("ADV7 i=%u CONNECT interval=%u", restartCount + 1, period.load());
        report();
        if (mode == Mode::Hid && !stopping && connected()) hid91::onLink();
        if (stopping && connected()) NimBLEDevice::getServer()->disconnect(handle());
    }
    consumeWrites();
    if (ended.load()) {
        ended.store(false);
        report();
        OUT("LINK att=%u reason=%d", reads() + writes() + nSubscribe.load(), reason.load());
        pending = 0;
        security86::challenge = 0;
        const uint32_t elapsed = millis() - started;
        if (!stopping && mode == Mode::Hid && (hid91::reconnecting() || hid91::pairing())) {
            if (hid91::restart()) {
                OUT("REARM n=%u left_ms=%u", ++restartCount, hid91::reconnecting() ? 0u : duration - elapsed);
                hid91::state();
                return;
            }
            clearState();
            OUT("ERR REARM");
            return;
        }
        if (!stopping && mode == Mode::Auto && elapsed < duration) {
            if (NimBLEDevice::getAdvertising()->start(0, advDirected ? &advTarget : nullptr)) {
                OUT("REARM n=%u left_ms=%u", ++restartCount, duration - elapsed);
                return;
            }
            clearState();
            OUT("ERR REARM");
            return;
        }
        const bool manual = stopping;
        clearState();
        if (manual) OUT("OK STOP");
        else OUT("OK END");
        return;
    }
    if (connected()) {
        if (!stopping) {
            if (mode == Mode::Hid) hid91::poll();
            else publish();
            // A two-line statistics dump can stall a gamepad for an entire
            // connection interval. Keep its counters available on demand.
            if (hid91::kind!=hid91::Kind::Gamepad && millis() - lastReport >= 1500) {
                lastReport = millis();
                report();
            }
        }
        return;
    }
    if (millis() - started >= duration && !(mode == Mode::Hid && hid91::reconnecting())) {
        if (!NimBLEDevice::stopAdvertising() || connected() || ended.load()) return;
        const bool cast = casting();
        clearState();
        if (cast) OUT("OK DONE duration_ms=%u", duration);
        else OUT("OK NO_LINK");
    }
}

static bool command(char* line) {
    if (!strcmp_P(line, PSTR("STOP")) || !strcmp_P(line, PSTR("DISC"))) {
        if (!busy()) return false;
        stop();
        return true;
    }
    if (connected() && !strcmp_P(line, PSTR("DLE"))) {
        NimBLEDevice::getServer()->setDataLen(handle(), 32);
        OUT("OK DLE REQUESTED octets=32");
        return true;
    }
    if (connected() && !strcmp_P(line, PSTR("MTU?"))) {
        OUT("OK MTU %u", mtu());
        return true;
    }
    const bool send = !strncmp_P(line, PSTR("SEND "), 5);
    const bool discover = !strncmp_P(line, PSTR("DISCOVER "), 9);
    const bool scanAdv = !strncmp_P(line, PSTR("SCANADV "), 8);
    const bool autoPhone = !strcmp_P(line, PSTR("PHONEAUTO"));
    const bool gatt = !strcmp_P(line, PSTR("GATT"));
    const bool serve = autoPhone || gatt || !strcmp_P(line, PSTR("PHONE"));
    const bool read = !strcmp_P(line, PSTR("DATA?"));
    const bool name = !strncmp_P(line, PSTR("NAME "), 5);
    const bool peer = !strncmp_P(line, PSTR("PEER "), 5);
    if (!send && !discover && !scanAdv && !serve && !read && !name && !peer && strncmp_P(line, PSTR("DATA "), 5))
        return false;
    if (busy()) {
        OUT("ERR BUSY");
        return true;
    }
    if (serve) {
        if (!built && serviceCount && !discard()) {
            OUT("ERR INIT");
            return true;
        }
        for (unsigned i = 0; i < active.ns; ++i) {
            if (v7::profile::secondary(active, i)) {
                OUT("ERR SECONDARY UNSUPPORTED");
                return true;
            }
        }
        if (gatt && !selectPeer()) {
            OUT("ERR PEER FILTER");
            return true;
        }
        if (!phone(autoPhone ? Mode::Auto : gatt ? Mode::Gatt : Mode::Phone)) {
            clearState();
            OUT("ERR ADVERTISING");
        } else if (gatt) OUT("OK GATT");
        else if (autoPhone) OUT("OK PHONE AUTO");
        else OUT("OK PHONE");
    } else if (send || discover || scanAdv) {
        const char* arg = line + (send ? 5 : discover ? 9 : 8);
        if (strncmp(arg, "0 ", 2)) {
            OUT("ERR CHANNEL UNSUPPORTED");
            return true;
        }
        unsigned n = 0;
        arg += 2;
        while (*arg >= '0' && *arg <= '9' && n <= 600) n = n * 10 + (*arg++ - '0');
        if (*arg || !n || n > 600) OUT("ERR RANGE");
        else if (scanAdv && !selectPeer()) OUT("ERR PEER FILTER");
        else if (!broadcast(!send, scanAdv, n)) {
            clearState();
            OUT("ERR BROADCAST");
        }
    } else if (peer) {
        const size_t len = strlen(line + 5);
        char arg[15]{};
        if (len == 12 || (len == 14 && line[17] == ' ' && (line[18] == 'P' || line[18] == 'R'))) {
            memcpy(arg, line + 5, 12);
            arg[12] = ' ';
            arg[13] = len == 14 && line[18] == 'P' ? '0' : '1';
        }
        if (!parseAddress86(arg, scanner)) OUT("ERR PEER");
        else OUT("OK PEER");
    } else if (read) showPayload();
    else if (name) {
        const size_t n = strlen(line + 5);
        if (!n || n > 26) OUT("ERR NAME");
        else {
            ad[0] = 2; ad[1] = 1; ad[2] = 4; ad[3] = n + 1; ad[4] = 9;
            memcpy(ad + 5, line + 5, n);
            adLen = n + 5;
            showPayload();
        }
    } else {
        uint8_t temp[31];
        const int n = !strcmp(line + 5, "-") ? 0 : unhex(line + 5, temp, sizeof(temp));
        if (n < 0) {
            OUT("ERR HEX");
            return true;
        }
        for (int i = 0; i < n;) {
            const int size = temp[i++];
            if (!size || i + size > n) {
                OUT("ERR AD_LENGTH");
                return true;
            }
            i += size;
        }
        memcpy(ad, temp, n);
        adLen = n;
        showPayload();
    }
    return true;
}
} // namespace server86
