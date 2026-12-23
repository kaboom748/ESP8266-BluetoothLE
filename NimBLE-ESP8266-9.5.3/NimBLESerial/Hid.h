// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// Included by Peripheral.h. HID owns the GATT database for a single session.
// The editable profile and the on-flash settings remain untouched.
namespace server86 { namespace hid91 {

// The numeric values are permanent EEPROM slot IDs. UART shares session
// management with HID, but never advertises or creates an HID service.
enum class Kind : uint8_t { Off, Keyboard, Mouse, Gamepad, Uart };
static Kind kind = Kind::Off;
static const char* profileName(Kind k) {
    switch (k) {
    case Kind::Keyboard: return "KEYBOARD";
    case Kind::Mouse: return "MOUSE";
    case Kind::Gamepad: return "GAMEPAD";
    case Kind::Uart: return "UART";
    default: return "OFF";
    }
}
static Kind parseProfile(const char* s) {
    for (unsigned i=1;i<=unsigned(Kind::Uart);++i)
        if (!strcmp(s,profileName(Kind(i)))) return Kind(i);
    return Kind::Off;
}
static const char* deviceLabel() {
    switch (kind) {
    case Kind::Keyboard: return "Wemo Keys";
    case Kind::Mouse: return "Wemo Mouse";
    case Kind::Gamepad: return "Wemo Pad";
    case Kind::Uart: return "WemoUART";
    default: return "";
    }
}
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
static ble_addr_t keyId{1,{}}, mouseId{1,{}}, padId{1,{}}, uartId{1,{}};
static NimBLEAddress primaryId;
#endif
static void prepareIdentities() {
#if WB911_IDENTITIES
    separate = wb95_prepare_identities(keyId.val,mouseId.val,padId.val,uartId.val);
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
    return separate && (!memcmp(addr.getVal(),keyId.val,6) || !memcmp(addr.getVal(),mouseId.val,6) ||
                        !memcmp(addr.getVal(),padId.val,6) || !memcmp(addr.getVal(),uartId.val,6));
#else
    (void)addr;
    return false;
#endif
}
static void addresses(char* primary,char* keyboard,char* mouse,char* gamepad,char* uart) {
#if WB911_IDENTITIES
    if (separate) {
        formatAddress86(kind==Kind::Off ? NimBLEDevice::getAddress() : primaryId,primary);
        formatAddress86(NimBLEAddress(keyId),keyboard);
        formatAddress86(NimBLEAddress(mouseId),mouse);
        formatAddress86(NimBLEAddress(padId),gamepad);
        formatAddress86(NimBLEAddress(uartId),uart);
    }
#else
    (void)primary; (void)keyboard; (void)mouse; (void)gamepad; (void)uart;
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
static void forget(Kind selected) {
    if (busy()) { OUT("ERR BUSY"); return; }
    if (!separate || selected==Kind::Off || !wb911_select_identity(uint8_t(selected))) { OUT("ERR HID FORGET"); return; }
    const bool ok = !NimBLEDevice::getNumBonds() || NimBLEDevice::deleteAllBonds();
    if (restoreIdentity() && ok) OUT("OK HID FORGET %s",profileName(selected));
    else OUT("ERR HID FORGET");
}
#endif
static const char* name() {
    return profileName(kind);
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

// Game Pad, report ID 3. Sixteen buttons, 8-way hat (8 is the null
// position), four padding bits and four independent signed axes.
static const uint8_t padMap[] PROGMEM = {
    0x05,1, 0x09,5, 0xa1,1, 0x85,3,
    0x05,9, 0x19,1, 0x29,16, 0x15,0, 0x25,1,
    0x75,1, 0x95,16, 0x81,2,
    0x05,1, 0x09,0x39, 0x15,0, 0x25,7, 0x35,0, 0x46,0x3b,1,
    0x65,0x14, 0x75,4, 0x95,1, 0x81,0x42, 0x81,3,
    0x65,0, 0x35,0, 0x45,0,
    0x09,0x30, 0x09,0x31, 0x09,0x33, 0x09,0x34,
    0x15,0x81, 0x25,0x7f, 0x75,8, 0x95,4, 0x81,2, 0xc0
};
static NimBLEUUID nus(uint8_t id) {
    // Nordic UART Service, little-endian UUID. 1 service, 2 RX, 3 TX.
    const uint8_t bytes[16]={0x9e,0xca,0xdc,0x24,0x0e,0xe5,0xa9,0xe0,
                             0x93,0xf3,0xa3,0xb5,id,0,0x40,0x6e};
    return NimBLEUUID(bytes,sizeof(bytes));
}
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
static unsigned padInterval() {
    return kind==Kind::Gamepad && connected() ? period.load() : 0;
}
static void resetPad();
static void state(bool force = true) {
    const bool enc = encrypted(), sub = subscribed(), pause = suspended.load(), legacy = boot.load();
    const unsigned light = leds.load();
    const bool ok = enc && sub && !pause && !stopping;
    const bool window = pairing(), saved = bonded(kind);
    const uint16_t bits = (saved << 11) | (window << 10) | (light << 5) |
                          (legacy << 4) | (pause << 3) | (sub << 2) | (enc << 1) | ok;
    static unsigned lastInterval;
    const unsigned interval=padInterval();
    if (!force && previous == bits && interval==lastInterval) return;
    lastInterval=interval;
    previous = bits;
    if (kind==Kind::Gamepad) {
        OUT("HIDSTATE mode=GAMEPAD ready=%u encrypted=%u subscribed=%u leds=0 suspended=%u boot=0 pairing=%u bonded=%u padInterval=%u",
            ok,enc,sub,pause,window,saved,interval);
        return;
    }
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
        if (kind == Kind::Uart) {
            // Reuse the existing single-producer GATT write queue. The
            // sketch drains this on loop(), never from a NimBLE callback.
            if (c != output || !peer.isEncrypted() || (secMode && !peer.isAuthenticated()) ||
                (separate && (!peer.isBonded() || !bonded(kind)))) return;
            const uint8_t h=head.load(), next=(h+1)&3;
            if (!v.size() || v.size()>20 || next==tail.load()) {
                dropped.store(dropped.load()+1);
                return;
            }
            Change& msg=writesIn[h];
            msg.index=0xff;
            msg.len=v.size();
            memcpy(msg.bytes,v.data(),msg.len);
            head.store(next);
            return;
        }
        if (v.size()!=1) return;
        const uint8_t b = v.data()[0];
        if (c == control) {
            if (b <= 1) suspended.store(b == 0);
        } else if (c == protocol) {
            if (b <= 1 && kind!=Kind::Gamepad) boot.store(b == 0);
            else c->setValue(uint8_t(!boot.load()));
        } else if (peer.isEncrypted()) leds.store(b & 31);
        nWrite.store(nWrite.load()+1);
    }
    void onRead(NimBLECharacteristic*, NimBLEConnInfo& peer) override {
        if (peer.getConnHandle() == handle()) nRead.store(nRead.load()+1);
    }
};
static Reports reports;

static bool build() {
    auto* s = NimBLEDevice::createServer();
    if (!s) return false;
    s->setCallbacks(&callbacks, false);
    s->advertiseOnDisconnect(false);
    if (kind==Kind::Uart) {
        serviceCount=1;
        auto* svc=s->createService(nus(1));
        if (!svc) return false;
        // RX is written by the remote host. TX is notified by this device.
        output=svc->createCharacteristic(nus(2),NIMBLE_PROPERTY::WRITE |
                       NIMBLE_PROPERTY::WRITE_NR | NIMBLE_PROPERTY::WRITE_ENC,20);
        input=svc->createCharacteristic(nus(3),NIMBLE_PROPERTY::NOTIFY,20);
        if (!input || !output) return false;
        output->setCallbacks(&reports);
        input->setCallbacks(&reports);
        return s->start();
    }
    const bool keys=kind==Kind::Keyboard, pad=kind==Kind::Gamepad;
    // The wrapper only holds pointers. Server owns each service and its values.
    serviceCount = 3;
    NimBLEHIDDevice device(s);
    uint8_t map[sizeof(padMap)];
    static_assert(sizeof(mouseMap)<=sizeof(map) && sizeof(keyboardMap)<=sizeof(map),"HID report map buffer");
    const size_t n = keys ? sizeof(keyboardMap) : pad ? sizeof(padMap) : sizeof(mouseMap);
    memcpy_P(map, keys ? keyboardMap : pad ? padMap : mouseMap, n);
    device.setReportMap(map,n);
    if (device.getReportMap()->getLength() != n) return false;
    device.setHidInfo(0,2);
    // Experimental product identifiers, no commercial device impersonation.
    device.setPnp(1,0xffff,keys ? 0x9101 : pad ? 0x9303 : 0x9102,pad ? 0x0903 : 0x0901);
    device.setBatteryLevel(100);
    protocol = device.getProtocolMode();
    control = device.getHidControl();
    protocol->setCallbacks(&reports);
    control->setCallbacks(&reports);
    device.getReportMap()->setCallbacks(&reports);
    input = device.getInputReport(uint8_t(kind));
    if (!input) return false;
    if (pad) {
        const uint8_t neutral[7]={0,0,8,0,0,0,0};
        input->setValue(neutral,sizeof(neutral));
        input->setCallbacks(&reports);
        return s->start();
    }
    const uint16_t rd = NIMBLE_PROPERTY::READ | NIMBLE_PROPERTY::READ_ENC;
    auto* svc = device.getHidService();
    bootInput = svc->createCharacteristic(NimBLEUUID(uint16_t(keys ? 0x2a22 : 0x2a33)),
                                          rd | NIMBLE_PROPERTY::NOTIFY,keys ? 8 : 3);
    if (!bootInput) return false;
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
    resetPad();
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
        const char* label = deviceLabel();
        if (kind==Kind::Uart) {
            if (!data.addServiceUUID(nus(1))) return false;
        } else if (!data.setAppearance(keys ? HID_KEYBOARD : kind==Kind::Gamepad ? 0x03c4 : HID_MOUSE) ||
                   !data.addServiceUUID(NimBLEUUID(uint16_t(0x1812)))) return false;
        // 12..16 units of 1.25 ms. The central selects the actual interval.
        if (kind==Kind::Gamepad && !data.setPreferredParams(12,16)) return false;
        if (!data.setName(label) || !response.setName(label)) return false;
    }
    a->setScanFilter(secFilter,secFilter);
    a->setAdvertisingInterval(separate && discoverable ? 48 : (advMs * 8u + 2u) / 5u);
    a->enableScanResponse(discoverable);
    return a->setAdvertisementData(data) && a->setScanResponseData(response) && a->start();
}
static bool restart() {
    resetPad();
    // Re-advertising reuses the characteristic. Never expose the last
    // held position to a reconnecting host through a Report read.
    if (kind==Kind::Gamepad && input) {
        const uint8_t center[7]={0,0,8,0,0,0,0};
        input->setValue(center,sizeof(center));
    }
    // A new link starts in report mode with no pending input or subscriptions.
    // NimBLE restores the saved CCCDs only after resuming encryption.
    reportSub = bootSub = suspended = boot = false;
    leds = 0;
    releasing = false;
    if (protocol) protocol->setValue(uint8_t(1));
    if (output) output->setValue(uint8_t(0));
    if (bootOutput) bootOutput->setValue(uint8_t(0));
    return advertise();
}
static bool start(Kind selected, bool pair) {
    if (!available() || !discard()) return false;
#if WB911_IDENTITIES
    primaryId = NimBLEDevice::getAddress();
    if (!wb911_select_identity(uint8_t(selected))) return false;
    NimBLEDevice::setSecurityInitKey(BLE_SM_PAIR_KEY_DIST_ENC | BLE_SM_PAIR_KEY_DIST_ID);
    NimBLEDevice::setSecurityRespKey(BLE_SM_PAIR_KEY_DIST_ENC | BLE_SM_PAIR_KEY_DIST_ID);
#endif
    kind = selected;
    NimBLEDevice::setSecurityAuth(true, secMode != 0, true);
    if (!NimBLEDevice::setDeviceName(deviceLabel()) || !build()) return false;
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
    resetPad();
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
    const size_t len = kind == Kind::Keyboard ? 8 : kind == Kind::Gamepad ? 7 : legacy ? 3 : 4;
    if (!c->notify(bytes, len, h)) return false;
    // A custom NimBLE notification does not change the readable GATT
    // value. Windows can also query the current state via GetInputReport.
    // Publish exactly the last accepted report, including neutral. The
    // report ID belongs to the Report Reference, outside the seven bytes.
    if (kind==Kind::Gamepad) c->setValue(bytes,len);
    ++sentNotify;
    return true;
}
static bool release() {
    uint8_t zero[8]{};
    if (kind==Kind::Gamepad) zero[2]=8;
    lastAttempt = millis();
    if (!send(zero)) return false;
    releasing = false;
    return true;
}
#include "PadLive.h"
#include "PadSimulator.h"
static void resetPad(){pad951::live={};sim953::reset();}
static void poll() {
    if (separate && !bonded(kind) && !pairing()) {
        stopping = NimBLEDevice::getServer()->disconnect(handle());
        return;
    }
    state(false);
    if (kind==Kind::Gamepad) {
        if (sim953::active()) {sim953::poll();return;}
        pad951::poll();
    }
    if (!releasing) return;
    const uint32_t now = millis();
    // The old HID PAD command is a tap for pre-9.5.1 consoles. Live
    // reports use explicit button state with no fixed pulse duration.
    if (now - pressedAt < 35u || now - lastAttempt < 10) return;
    if (!release() && now - pressedAt >= 1000 && connected()) {
        OUT("ERR HID RELEASE");
        stopping = NimBLEDevice::getServer()->disconnect(handle());
    }
}

static bool decimal(const char*& p, int& value, bool sign=false, int limit=255) {
    const bool neg = sign && *p=='-';
    if (neg) ++p;
    value = 0;
    if (*p < '0' || *p > '9') return false;
    while (*p>='0' && *p<='9') {
        value = 10*value + *p++ - '0';
        if (value > (sign ? 127 : limit)) return false;
    }
    if (neg) value = -value;
    return true;
}
static void uartTx(const char* text) {
    if (kind!=Kind::Uart || !ready()) { OUT("ERR UART NOT_READY"); return; }
    uint8_t bytes[20];
    const int n=unhex(text,bytes,sizeof(bytes));
    if (n<=0) { OUT("ERR UART DATA"); return; }
    if (!input->notify(bytes,n,handle())) { OUT("ERR UART SEND"); return; }
    ++sentNotify;
    OUT("OK UART TX");
}
static void command(const char* s) {
    bool pair = false;
#if WB911_IDENTITIES
    if (!strncmp_P(s,PSTR("FORGET "),7)) { forget(parseProfile(s+7)); return; }
    if (!strncmp_P(s,PSTR("PAIR "),5)) { pair = true; s += 5; }
#endif
    const Kind selected=parseProfile(s);
    if (selected!=Kind::Off) {
        if (busy()) { OUT("ERR BUSY"); return; }
        if (separate && bonded(selected)==pair) {
            if (pair) OUT("ERR HID ALREADY_PAIRED");
            else OUT("ERR HID PAIR_FIRST");
            return;
        }
        if (!start(selected,pair)) {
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
    if (sim953::active()) {
        if (!strcmp_P(s,PSTR("RELEASE"))) {
            sim953::stop();
            if (!sim953::active()) OUT("OK HID RELEASE");
            else OUT("ERR HID RELEASE");
        } else OUT("ERR HID BUSY");
        return;
    }
    if (kind==Kind::Uart || !ready()) { OUT("ERR HID NOT_READY"); return; }
    if (!strcmp_P(s,PSTR("RELEASE"))) {
        if (release()) {
            if (kind==Kind::Gamepad) pad951::cancel();
            OUT("OK HID RELEASE");
        }
        else OUT("ERR HID RELEASE");
        return;
    }
    if (releasing || (kind==Kind::Gamepad && pad951::active())) { OUT("ERR HID BUSY"); return; }
    int a,b,c;
    uint8_t data[8]{};
    const char* op = nullptr;
    bool pulse = false;
    if (kind == Kind::Gamepad && !strncmp_P(s,PSTR("PAD "),4)) {
        s+=4;
        int x,y,rx,ry;
        if (decimal(s,a,false,65535) && *s++==' ' && decimal(s,b,false,8) && *s++==' ' &&
            decimal(s,x,true) && *s++==' ' && decimal(s,y,true) && *s++==' ' &&
            decimal(s,rx,true) && *s++==' ' && decimal(s,ry,true) && !*s) {
            op="PAD"; data[0]=a; data[1]=a>>8; data[2]=b;
            data[3]=x; data[4]=y; data[5]=rx; data[6]=ry;
            pulse=a || b!=8 || x || y || rx || ry;
        }
    } else if (kind == Kind::Keyboard && !strncmp_P(s,PSTR("KEY "),4)) {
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
