// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// Included by Peripheral.h. HID owns the GATT database for a single session.
// The editable profile and the on-flash settings remain untouched.
namespace server86 { namespace hid91 {

enum class Kind : uint8_t { Off, Keyboard, Mouse };
static Kind kind = Kind::Off;
// A Windows host caches GATT by peer identity. Keep each fixed database on
// its own address and restore the user's GATT address on every exit path.
static bool separate;
static bool bonded(Kind slot) {
#if WB912_PAIRING
    return separate && slot!=Kind::Off && (wb912_bonds() & (1u<<unsigned(slot)));
#else
    (void)slot;
    return false;
#endif
}
static bool pairing() {
    return separate && kind!=Kind::Off && !bonded(kind) && millis()-started<duration;
}
static bool reconnecting() { return bonded(kind); }
#if WB911_IDENTITIES
static ble_addr_t keyId{1,{}}, mouseId{1,{}};
static NimBLEAddress primaryId;
#endif
static void prepareIdentities() {
#if WB911_IDENTITIES
    separate = wb911_prepare_identities(keyId.val,mouseId.val);
    if (!separate) OUT("ERR HID IDENTITY_STORE");
#endif
}
static bool available() {
#if WB911_IDENTITIES
    return separate;
#else
    return true; // Stock ESP32 NimBLE uses its native address and bond store.
#endif
}
static bool reserved(const NimBLEAddress& addr) {
#if WB911_IDENTITIES
    return separate && (!memcmp(addr.getVal(),keyId.val,6) || !memcmp(addr.getVal(),mouseId.val,6));
#else
    (void)addr;
    return false;
#endif
}
static void addresses(char* primary,char* keyboard,char* mouse) {
#if WB911_IDENTITIES
    if (separate) {
        formatAddress86(kind==Kind::Off ? NimBLEDevice::getAddress() : primaryId,primary);
        formatAddress86(NimBLEAddress(keyId),keyboard);
        formatAddress86(NimBLEAddress(mouseId),mouse);
    }
#else
    (void)primary; (void)keyboard; (void)mouse;
#endif
}
#if WB911_IDENTITIES
static bool restoreIdentity() {
    if (wb911_select_identity(0)) return true;
    // Fail closed. Never advertise a regular profile under a HID address.
    separate = ready86 = false;
    OUT("ERR HID RESTORE");
    return false;
}
static void forget(bool keys) {
    if (busy()) { OUT("ERR BUSY"); return; }
    if (!separate || !wb911_select_identity(keys ? 1 : 2)) { OUT("ERR HID FORGET"); return; }
    const bool ok = !NimBLEDevice::getNumBonds() || NimBLEDevice::deleteAllBonds();
    if (restoreIdentity() && ok) OUT("OK HID FORGET %s",keys ? "KEYBOARD" : "MOUSE");
    else OUT("ERR HID FORGET");
}
#endif
static const char* name() {
    return kind == Kind::Keyboard ? "KEYBOARD" : kind == Kind::Mouse ? "MOUSE" : "OFF";
}

// Keyboard report ID 1. Eight modifier bits, a reserved byte and six key
// slots. The opposite direction carries five LED bits and three padding bits.
static const uint8_t keyboardMap[] PROGMEM = {
    0x05,1, 0x09,6, 0xa1,1, 0x85,1,
    0x05,7, 0x19,0xe0, 0x29,0xe7, 0x15,0, 0x25,1,
    0x75,1, 0x95,8, 0x81,2, 0x75,8, 0x95,1, 0x81,1,
    0x05,8, 0x19,1, 0x29,5, 0x75,1, 0x95,5, 0x91,2,
    0x75,3, 0x95,1, 0x91,1,
    0x05,7, 0x19,0, 0x29,0x73, 0x25,0x73, 0x75,8, 0x95,6, 0x81,0, 0xc0
};
// Mouse report ID 2. Three buttons, five padding bits and signed relative
// X, Y and wheel. The report ID lives in 0x2908, outside the GATT value.
static const uint8_t mouseMap[] PROGMEM = {
    0x05,1, 0x09,2, 0xa1,1, 0x85,2, 0x09,1, 0xa1,0,
    0x05,9, 0x19,1, 0x29,3, 0x15,0, 0x25,1,
    0x75,1, 0x95,3, 0x81,2, 0x75,5, 0x95,1, 0x81,1,
    0x05,1, 0x09,0x30, 0x09,0x31, 0x09,0x38,
    0x15,0x81, 0x25,0x7f, 0x75,8, 0x95,3, 0x81,6, 0xc0,0xc0
};

static NimBLECharacteristic *input, *bootInput, *protocol, *control, *output, *bootOutput;
static std::atomic<bool> reportSub{false}, bootSub{false}, suspended{false}, boot{false};
static std::atomic<uint8_t> leds{0};
static uint16_t previous = 0xffff;
// The release is scheduled on the board, even if the USB cable goes away.
static bool releasing;
static uint32_t pressedAt, lastAttempt;
static bool subscribed() { return boot.load() ? bootSub.load() : reportSub.load(); }
static bool encrypted() {
    if (kind == Kind::Off || !connected()) return false;
    const auto info = NimBLEDevice::getServer()->getPeerInfoByHandle(handle());
    return info.isEncrypted() && (!secMode || info.isAuthenticated()) &&
           (!separate || (info.isBonded() && bonded(kind)));
}
static bool ready() {
    return !stopping && subscribed() && !suspended.load() && encrypted();
}
static void state(bool force = true) {
    const bool enc = encrypted(), sub = subscribed(), pause = suspended.load(), legacy = boot.load();
    const unsigned light = leds.load();
    const bool ok = enc && sub && !pause && !stopping;
    const bool window = pairing(), saved = bonded(kind);
    const uint16_t bits = (saved << 11) | (window << 10) | (light << 5) |
                          (legacy << 4) | (pause << 3) | (sub << 2) | (enc << 1) | ok;
    if (!force && previous == bits) return;
    previous = bits;
    OUT("HIDSTATE mode=%s ready=%u encrypted=%u subscribed=%u leds=%u suspended=%u boot=%u pairing=%u bonded=%u",
        name(),ok,enc,sub,light,pause,legacy,window,saved);
}

class Reports final : public NimBLECharacteristicCallbacks {
    void onSubscribe(NimBLECharacteristic* c, NimBLEConnInfo& peer, uint16_t mask) override {
        if (peer.getConnHandle() != handle()) return;
        if (c == input) reportSub.store(mask & 1);
        if (c == bootInput) bootSub.store(mask & 1);
        nSubscribe.store(nSubscribe.load()+1);
    }
    void onWrite(NimBLECharacteristic* c, NimBLEConnInfo& peer) override {
        if (peer.getConnHandle() != handle()) return;
        const auto v = c->getValue();
        if (v.size()!=1) return;
        const uint8_t b = v.data()[0];
        if (c == control) {
            if (b <= 1) suspended.store(b == 0);
        } else if (c == protocol) {
            if (b <= 1) boot.store(b == 0);
            else c->setValue(uint8_t(!boot.load()));
        } else if (peer.isEncrypted()) leds.store(b & 31);
        nWrite.store(nWrite.load()+1);
    }
    void onRead(NimBLECharacteristic*, NimBLEConnInfo& peer) override {
        if (peer.getConnHandle() == handle()) nRead.store(nRead.load()+1);
    }
};
static Reports reports;

static bool build(bool keys) {
    auto* s = NimBLEDevice::createServer();
    if (!s) return false;
    s->setCallbacks(&callbacks, false);
    s->advertiseOnDisconnect(false);
    // The wrapper only holds pointers. Server owns each service and its values.
    serviceCount = 3;
    NimBLEHIDDevice device(s);
    uint8_t map[sizeof(keyboardMap)];
    static_assert(sizeof(mouseMap) <= sizeof(map), "HID report map buffer");
    const size_t n = keys ? sizeof(keyboardMap) : sizeof(mouseMap);
    memcpy_P(map, keys ? keyboardMap : mouseMap, n);
    device.setReportMap(map,n);
    if (device.getReportMap()->getLength() != n) return false;
    device.setHidInfo(0,2);
    // Experimental product identifiers, no commercial device impersonation.
    device.setPnp(1,0xffff,keys ? 0x9101 : 0x9102,0x0901);
    device.setBatteryLevel(100);
    protocol = device.getProtocolMode();
    control = device.getHidControl();
    protocol->setCallbacks(&reports);
    control->setCallbacks(&reports);
    device.getReportMap()->setCallbacks(&reports);
    input = device.getInputReport(keys ? 1 : 2);
    const uint16_t rd = NIMBLE_PROPERTY::READ | NIMBLE_PROPERTY::READ_ENC;
    auto* svc = device.getHidService();
    bootInput = svc->createCharacteristic(NimBLEUUID(uint16_t(keys ? 0x2a22 : 0x2a33)),
                                          rd | NIMBLE_PROPERTY::NOTIFY,keys ? 8 : 3);
    if (!input || !bootInput) return false;
    uint8_t zero[8]{};
    input->setValue(zero,keys ? 8 : 4);
    bootInput->setValue(zero,keys ? 8 : 3);
    input->setCallbacks(&reports);
    bootInput->setCallbacks(&reports);
    if (keys) {
        output = device.getOutputReport(1);
        bootOutput = svc->createCharacteristic(NimBLEUUID(uint16_t(0x2a32)),
            rd | NIMBLE_PROPERTY::WRITE | NIMBLE_PROPERTY::WRITE_NR | NIMBLE_PROPERTY::WRITE_ENC,1);
        if (!output || !bootOutput) return false;
        output->setValue(uint8_t(0));
        bootOutput->setValue(uint8_t(0));
        output->setCallbacks(&reports);
        bootOutput->setCallbacks(&reports);
    }
    return s->start();
}
static void finish() {
#if defined(ESP8266)
    hidUart::active = false;
#endif
    kind = Kind::Off;
    input = bootInput = protocol = control = output = bootOutput = nullptr;
    reportSub = bootSub = suspended = boot = false;
    leds = 0;
    releasing = false;
#if WB911_IDENTITIES
    NimBLEDevice::setSecurityInitKey(BLE_SM_PAIR_KEY_DIST_ENC);
    NimBLEDevice::setSecurityRespKey(BLE_SM_PAIR_KEY_DIST_ENC);
    if (!restoreIdentity()) { state(); return; }
#endif
    security86::configure();
    NimBLEDevice::setDeviceName(active.name);
    // Leave the stopped database for discard() before the next server build.
    state();
}
static bool advertise() {
    const bool keys = kind == Kind::Keyboard;
    const bool discoverable = !separate || pairing();
    if (!discoverable && !bonded(kind)) return false;
    auto* a = NimBLEDevice::getAdvertising();
    if (!a || !a->reset() || !a->setConnectableMode(BLE_GAP_CONN_MODE_UND) ||
        !a->setDiscoverableMode(discoverable ? BLE_GAP_DISC_MODE_GEN : BLE_GAP_DISC_MODE_NON)) return false;
    NimBLEAdvertisementData data, response;
    if (!data.setFlags(discoverable ? 6 : 4)) return false;
    if (discoverable) {
        const char* label = keys ? "Wemo Keys" : "Wemo Mouse";
        if (!data.setAppearance(keys ? HID_KEYBOARD : HID_MOUSE) ||
            !data.addServiceUUID(NimBLEUUID(uint16_t(0x1812))) ||
            !data.setName(label) || !response.setName(label)) return false;
    }
    a->setScanFilter(secFilter,secFilter);
    a->setAdvertisingInterval(separate && discoverable ? 48 : (advMs * 8u + 2u) / 5u);
    a->enableScanResponse(discoverable);
    return a->setAdvertisementData(data) && a->setScanResponseData(response) && a->start();
}
static bool restart() {
    // A new link starts in report mode with no pending input or subscriptions.
    // NimBLE restores the saved CCCDs only after resuming encryption.
    reportSub = bootSub = suspended = boot = false;
    leds = 0;
    releasing = false;
    protocol->setValue(uint8_t(1));
    if (output) output->setValue(uint8_t(0));
    if (bootOutput) bootOutput->setValue(uint8_t(0));
    return advertise();
}
static bool start(bool keys, bool pair) {
    if (!available() || !discard()) return false;
#if WB911_IDENTITIES
    primaryId = NimBLEDevice::getAddress();
    if (!wb911_select_identity(keys ? 1 : 2)) return false;
    NimBLEDevice::setSecurityInitKey(BLE_SM_PAIR_KEY_DIST_ENC | BLE_SM_PAIR_KEY_DIST_ID);
    NimBLEDevice::setSecurityRespKey(BLE_SM_PAIR_KEY_DIST_ENC | BLE_SM_PAIR_KEY_DIST_ID);
#endif
    kind = keys ? Kind::Keyboard : Kind::Mouse;
    const char* label = keys ? "Wemo Keys" : "Wemo Mouse";
    NimBLEDevice::setSecurityAuth(true, secMode != 0, true);
    if (!NimBLEDevice::setDeviceName(label) || !build(keys)) return false;
    mode = Mode::Hid;
    started = millis();
    duration = 120000;
    restartCount = 0;
#if WB912_PAIRING
    if (pair ? !wb912_open_pairing() : !bonded(kind)) return false;
#else
    (void)pair;
#endif
#if defined(ESP8266)
    hidUart::active = true;
#endif
    return advertise();
}
static void onLink() {
    if (!encrypted() && !subscribed()) NimBLEDevice::startSecurity(handle());
    state();
}

// Send to the one subscribed, secured peer. Only the neutral report is ever
// retried. Disconnect if a neutral report cannot be queued for one second.
static bool send(const uint8_t* bytes) {
    const uint16_t h = handle();
    if (h == 0xffff || !ready()) return false;
    const bool legacy = boot.load();
    auto* c = legacy ? bootInput : input;
    const size_t len = kind == Kind::Keyboard ? 8 : legacy ? 3 : 4;
    if (!c->notify(bytes, len, h)) return false;
    ++sentNotify;
    return true;
}
static bool release() {
    uint8_t zero[8]{};
    lastAttempt = millis();
    if (!send(zero)) return false;
    releasing = false;
    return true;
}
static void poll() {
    if (separate && !bonded(kind) && !pairing()) {
        stopping = NimBLEDevice::getServer()->disconnect(handle());
        return;
    }
    state(false);
    if (!releasing) return;
    const uint32_t now = millis();
    if (now - pressedAt < 35 || now - lastAttempt < 10) return;
    if (!release() && now - pressedAt >= 1000 && connected()) {
        OUT("ERR HID RELEASE");
        stopping = NimBLEDevice::getServer()->disconnect(handle());
    }
}

static bool decimal(const char*& p, int& value, bool sign=false) {
    const bool neg = sign && *p=='-';
    if (neg) ++p;
    value = 0;
    if (*p < '0' || *p > '9') return false;
    while (*p>='0' && *p<='9') {
        value = 10*value + *p++ - '0';
        if (value > (sign ? 127 : 255)) return false;
    }
    if (neg) value = -value;
    return true;
}
static void command(const char* s) {
    bool pair = false;
#if WB911_IDENTITIES
    if (!strcmp_P(s,PSTR("FORGET KEYBOARD"))) { forget(true); return; }
    if (!strcmp_P(s,PSTR("FORGET MOUSE"))) { forget(false); return; }
    if (!strncmp_P(s,PSTR("PAIR "),5)) { pair = true; s += 5; }
#endif
    const bool keys = !strcmp_P(s,PSTR("KEYBOARD"));
    if (keys || !strcmp_P(s,PSTR("MOUSE"))) {
        if (busy()) { OUT("ERR BUSY"); return; }
        if (separate && bonded(keys ? Kind::Keyboard : Kind::Mouse)==pair) {
            if (pair) OUT("ERR HID ALREADY_PAIRED");
            else OUT("ERR HID PAIR_FIRST");
            return;
        }
        if (!start(keys,pair)) {
            mode = Mode::Idle;
            if (kind != Kind::Off) finish();
            OUT("ERR HID START");
        } else {
            if (pair) OUT("OK HID PAIR %s",name());
            else OUT("OK HID %s",name());
            state();
        }
        return;
    }
    if (pair) { OUT("ERR HID ARG"); return; }
    if (!ready()) { OUT("ERR HID NOT_READY"); return; }
    if (!strcmp_P(s,PSTR("RELEASE"))) {
        if (release()) OUT("OK HID RELEASE");
        else OUT("ERR HID RELEASE");
        return;
    }
    if (releasing) { OUT("ERR HID BUSY"); return; }
    int a,b,c;
    uint8_t data[8]{};
    const char* op = nullptr;
    bool pulse = false;
    if (kind == Kind::Keyboard && !strncmp_P(s,PSTR("KEY "),4)) {
        s += 4;
        // Left GUI (Windows) alone is a modifier-only press. Keep usage
        // zero reserved for that single command, followed by auto-release.
        if (decimal(s,a) && *s++==' ' && decimal(s,b) && !*s &&
            ((b>=4 && b<=115) || (a==8 && b==0))) {
            op = "KEY"; data[0] = a; data[2] = b; pulse = true;
        }
    } else if (kind == Kind::Mouse && !strncmp_P(s,PSTR("MOVE "),5)) {
        s += 5;
        if (decimal(s,a,true) && *s++==' ' && decimal(s,b,true) && *s++==' ' && decimal(s,c,true) && !*s) {
            if (boot.load() && c) { OUT("ERR HID BOOT_WHEEL"); return; }
            op = "MOVE"; data[1] = a; data[2] = b; data[3] = c;
        }
    } else if (kind == Kind::Mouse && !strncmp_P(s,PSTR("CLICK "),6)) {
        s += 6;
        if (decimal(s,a) && !*s && (a==1 || a==2 || a==4)) {
            op = "CLICK"; data[0] = a; pulse = true;
        }
    }
    if (!op) { OUT("ERR HID ARG"); return; }
    if (!send(data)) { OUT("ERR HID SEND"); return; }
    if (pulse) { releasing = true; pressedAt = lastAttempt = millis(); }
    OUT("OK HID %s",op);
}
} } // namespace server86::hid91
