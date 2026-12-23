// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <atomic>

// Only the public NimBLE-Arduino API is used. GATT requests run in loop(),
// never in the NimBLE host task or in the cooperative controller callback.
namespace central86 {
enum class State : uint8_t { Idle, Scan, Dial, Peer, Closing };
static State state = State::Idle;
#if WB90_CAPTURE
static uint32_t scanStartUs, scanLengthUs;
#endif
static NimBLEClient* client;
static NimBLEAddress target;
static bool targeted;
static std::atomic<bool> scanEnded{false}, opened{false}, ended{false};
static uint32_t closingAt;
static bool closingTimer;
static uint8_t* prepared;
static uint16_t preparedSize, preparedHandle;

static bool busy() { return state != State::Idle; }
static bool connected() { return state == State::Peer && !ended && client && client->isConnected(); }
static uint16_t handle() { return connected() ? client->getConnHandle() : 0xffff; }
static uint16_t mtu() { return connected() ? client->getMTU() : NimBLEDevice::getMTU(); }
static const char* role() {
    if (state == State::Scan) return "SCANNING";
    if (state == State::Dial || state == State::Closing) return "CONNECTING";
    return connected() ? "CONNECTED" : "IDLE";
}
static void clearPrepared() {
    free(prepared);
    prepared = nullptr;
    preparedSize = preparedHandle = 0;
}

// Single producer (NimBLE callbacks), single consumer (serial loop).
// Scanning and peer mode are mutually exclusive. Share their queue.
// The callback never retains a pointer into NimBLE's temporary payload.
struct Report {
    uint8_t bytes[62];
    uint8_t mac[6];
    uint16_t h;
    uint8_t len, advLen, type, random;
    int8_t rssi;
};
static Report reports[3];
static std::atomic<uint32_t> head{0}, tail{0}, dropped{0};
static Report* reserve() {
    uint32_t pos = head.load(std::memory_order_relaxed);
    if (pos - tail.load(std::memory_order_acquire) >= 3) {
        dropped.store(dropped.load() + 1);
        return nullptr;
    }
    return &reports[pos % 3];
}
static void publish() { head.store(head.load(std::memory_order_relaxed) + 1, std::memory_order_release); }

static void notified(NimBLERemoteCharacteristic* chr, uint8_t* bytes, size_t len, bool notify) {
    if (!chr || len > 61 || ended) return;
    Report* r = reserve();
    if (!r) return;
    r->h = chr->getHandle();
    r->type = notify;
    r->len = len;
    if (len) memcpy(r->bytes, bytes, len);
    publish();
}

class ScanEvents final : public NimBLEScanCallbacks {
    void onResult(const NimBLEAdvertisedDevice* peer) override {
        if (scanEnded || !peer || !peer->isLegacyAdvertisement()) return;
        const auto& addr = peer->getAddress();
        if (targeted && !(target == addr)) return;
        const auto& data = peer->getPayload();
        size_t n = peer->getAdvLength();
        if (n > 31 || n > data.size() || data.size() - n > 31) return;
        Report* r = reserve();
        if (!r) return;
        for (unsigned i=0; i<6; ++i) r->mac[i] = addr.getVal()[5-i];
        r->random = addr.getType() & 1;
        r->h = 0;
        r->advLen = n;
        r->len = data.size();
        if (r->len) memcpy(r->bytes, data.data(), r->len);
        // NimBLE's legacy discovery event codes 2 and 3 are not air PDU codes.
        const auto t = peer->getAdvType();
        r->type = t == 2 ? 6 : t == 3 ? 2 : t;
        r->rssi = peer->getRSSI();
        publish();
    }
    void onScanEnd(const NimBLEScanResults&, int) override { scanEnded = true; }
};
static ScanEvents scanEvents;

class LinkEvents final : public NimBLEClientCallbacks {
    void onConnect(NimBLEClient*) override { opened = true; }
    void onConnectFail(NimBLEClient*, int) override { ended = true; }
    void onDisconnect(NimBLEClient*, int) override { ended = true; }
    void onAuthenticationComplete(NimBLEConnInfo& info) override { security86::auth(info); }
    void onPassKeyEntry(NimBLEConnInfo& info) override { security86::input(info); }
    void onConfirmPasskey(NimBLEConnInfo& info, uint32_t pin) override { security86::confirm(info, pin); }
    uint32_t onPassKeyDisplay(NimBLEConnInfo&) override { return security86::display(); }
};
static LinkEvents linkEvents;

static void report(const Report& r) {
    char data[125];
    if (r.h) {
        hexBytes(r.bytes, r.len, data);
        if (r.type) OUT("NOTIFY %04X %s", unsigned(r.h), r.len ? data : "-");
        else OUT("INDICATE %04X %s", unsigned(r.h), r.len ? data : "-");
        return;
    }
    char mac[13];
    hexBytes(r.mac, 6, mac);
    hexBytes(r.bytes, r.advLen, data);
    // Channel 0 and RSSI 127 indicate unavailable measurements.
    OUT("ADV 0 %s %c %u %d %s", mac, r.random ? 'R' : 'P', unsigned(r.type), int(r.rssi), r.advLen ? data : "-");
    if (r.len > r.advLen) {
        hexBytes(r.bytes + r.advLen, r.len - r.advLen, data);
        OUT("ADV 0 %s %c 4 %d %s", mac, r.random ? 'R' : 'P', int(r.rssi), data);
    }
}

static void poll() {
    if (!busy()) return;
#if WB90_CAPTURE
    // Do not let the temporary baseband divider stretch a scan by ~50%.
    // The normal NimBLE timeout is retained as a fallback.
    if (state==State::Scan && !scanEnded && uint32_t(wb90_capture_micros()-scanStartUs)>=scanLengthUs) {
        if (NimBLEDevice::getScan()->stop()) scanEnded=true;
    }
#endif
    uint32_t pos = tail.load(std::memory_order_relaxed);
    if (pos != head.load(std::memory_order_acquire)) {
        report(reports[pos % 3]);
        tail.store(pos + 1, std::memory_order_release);
        return;
    }
    if (state == State::Scan) {
        if (!scanEnded) return;
        NimBLEDevice::getScan()->clearResults();
        OUT("SCANSTAT reports=%u dropped=%u", unsigned(pos), unsigned(dropped.load()));
        state = State::Idle;
        OUT("CENTRAL IDLE");
        return;
    }
    if (ended) {
        // Disconnect callbacks precede NimBLE's final state change on the ESP32.
        if (!closingTimer) { closingAt = millis(); closingTimer = true; }
        if (millis() - closingAt < 20 || (client && client->isConnected())) return;
        if (state == State::Dial) OUT("ERR CONNECT");
        clearPrepared();
        if (client) NimBLEDevice::deleteClient(client);
        client = nullptr;
        if (dropped) OUT("CENTRALLINK dropped=%u", unsigned(dropped.load()));
        state = State::Idle;
        OUT("CENTRAL IDLE");
        return;
    }
    if (state == State::Dial && opened) {
        state = State::Peer;
        OUT("CENTRAL CONNECTED");
        OUT("MTU %u", unsigned(mtu()));
    } else if (state == State::Closing && client && client->isConnected()) {
        // A completed connection can race a cancelConnect() request.
        client->disconnect();
    }
}

static void stop() {
    if (state == State::Scan) {
        if (!NimBLEDevice::getScan()->stop()) { OUT("ERR STOP"); return; }
        scanEnded = true;
    } else if (client && state != State::Closing && !ended) {
        bool ok = client->isConnected() ? client->disconnect() : client->cancelConnect();
        if (!ok && !ended) { OUT("ERR STOP"); return; }
        state = State::Closing;
    }
}

static bool parsePeer(const char* mac, const char* kind) {
    uint8_t bytes[6];
    if (!mac || !kind || (*kind!='R' && *kind!='P') || kind[1] ||
        strlen(mac) != 12 || unhex(mac,bytes,6) != 6) return false;
    target = NimBLEAddress(bytes, *kind=='R' ? 1 : 0);
    return !target.isNull();
}
static void scan(unsigned seconds, bool active, bool repeat) {
    NimBLEScan* s = NimBLEDevice::getScan();
    if (!s) { OUT("ERR SCAN"); return; }
    scanEnded = false;
    // Request repeated reports only for an explicit observation session.
    // Preserve the bounded callback queue and report any overload in SCANSTAT.
    s->setScanCallbacks(&scanEvents, repeat);
    s->setInterval(scanInterval);
    s->setWindow(scanWindow);
    s->setFilterPolicy(secFilter ? 1 : 0);
    s->setActiveScan(active);
    s->setMaxResults(0);
#if WB90_CAPTURE
    scanStartUs=wb90_capture_micros();
    scanLengthUs=seconds*1000000u;
#endif
    if (!s->start(seconds * 1000u)) { OUT("ERR SCAN"); return; }
    state = State::Scan;
    OUT("CENTRAL SCANNING");
}

static void dial() {
    if (secFilter && !NimBLEDevice::onWhiteList(target)) { OUT("ERR FILTER"); return; }
    client = NimBLEDevice::createClient();
    if (!client) { OUT("ERR CLIENT"); return; }
    opened = false;
    ended = false;
    closingTimer = false;
    client->setClientCallbacks(&linkEvents, false);
    client->setConnectTimeout(12000);
    client->setConnectionParams(connInterval, connInterval, 0, connTimeout,
        uint32_t(scanInterval)*8/5, uint32_t(scanWindow)*8/5);
    state = State::Dial;
    OUT("CENTRAL CONNECTING");
    if (!client->connect(target, true, true, true)) ended = true;
}

using Service = NimBLERemoteService;
using Chr = NimBLERemoteCharacteristic;
using Attribute = NimBLERemoteValueAttribute;

static void uuidText(const NimBLEUUID& u, char* result) {
    NimBLEUUID id(u);
    if (id.bitSize() == 32) id.to128();
    unsigned n = id.bitSize()/8;
    uint8_t bytes[16];
    for (unsigned i=0; i<n; ++i) bytes[i] = id.getValue()[n-i-1];
    hexBytes(bytes,n,result);
}
static unsigned flags(const Chr& c) {
    return c.canBroadcast() | (c.canRead()<<1) | (c.canWriteNoResponse()<<2) |
        (c.canWrite()<<3) | (c.canNotify()<<4) | (c.canIndicate()<<5) |
        (c.canWriteSigned()<<6) | (c.hasExtendedProps()<<7);
}
static bool discover(uint16_t first, uint16_t last, bool desc) {
    char id[33];
    // Refresh deletes live characteristic callbacks. Keep the tree until disconnect.
    auto& services = client->getServices(client->getServices().empty());
    if (services.empty() || !connected()) return false;
    for (auto* svc : services) {
        if (!first) {
            uuidText(svc->getUUID(), id);
            OUT("SVC %04X %04X %s", unsigned(svc->getStartHandle()), unsigned(svc->getEndHandle()), id);
            continue;
        }
        if (svc->getStartHandle()>last || svc->getEndHandle()<first) continue;
        const auto& chars = svc->getCharacteristics(svc->getCharacteristics().empty());
        for (size_t i=0; i<chars.size(); ++i) {
            if (!connected()) return false;
            auto* c = chars[i];
            unsigned h = c->getHandle();
            if (!desc) {
                if (h-1<first || h-1>last) continue;
                uuidText(c->getUUID(), id);
                OUT("CHR %04X %04X %02X %s", h-1, h, flags(*c), id);
            } else {
                unsigned end = i+1<chars.size() ? chars[i+1]->getHandle()-2 : svc->getEndHandle();
                if (h>=last || end<first) continue;
                for (auto* d : c->getDescriptors(c->getDescriptors().empty())) {
                    unsigned dh = d->getHandle();
                    if (dh<first || dh>last) continue;
                    uuidText(d->getUUID(), id);
                    OUT("DSC %04X %s", dh, id);
                }
            }
        }
    }
    return connected();
}

// Resolve exact handles even when several services have the same UUID.
// Only enumerate the enclosing service / characteristic for a direct READ.
static Attribute* findAttribute(uint16_t h, Chr** parent = nullptr) {
    for (auto* s : client->getServices(client->getServices().empty())) {
        if (h<=s->getStartHandle() || h>s->getEndHandle() || !connected()) continue;
        Chr* previous = nullptr;
        for (auto* c : s->getCharacteristics(s->getCharacteristics().empty())) {
            if (h==c->getHandle()) return c;
            if (h<c->getHandle()) break;
            previous = c;
        }
        if (previous && connected()) {
            for (auto* d : previous->getDescriptors(previous->getDescriptors().empty())) {
                if (d->getHandle()==h) {
                    if (parent) *parent = previous;
                    return d;
                }
            }
        }
        break;
    }
    return nullptr;
}
static bool subscribe(uint16_t h, char mode) {
    Chr* parent = nullptr;
    auto* d = findAttribute(h, &parent);
    if (!d || !parent || !connected() || !(d->getUUID()==NimBLEUUID(uint16_t(0x2902)))) return false;
    if (mode=='0') return parent->unsubscribe(true);
    if (mode=='1' && parent->canNotify()) return parent->subscribe(true, notified, true);
    if (mode=='2' && parent->canIndicate()) return parent->subscribe(false, notified, true);
    return false;
}

static bool parse16(const char* arg, uint16_t& h) {
    uint8_t b[2];
    if (!arg || strlen(arg)!=4 || unhex(arg,b,2)!=2) return false;
    h = (unsigned(b[0])<<8) | b[1];
    return true;
}

static bool readValue(Attribute* a, NimBLEAttValue& value) {
    if (!a || !connected()) return false;
    // The 2.6.1 API sets the timestamp output only on successful reads,
    // including a successful zero-length value. Timestamp support may be off.
    time_t stamp = time_t(-1);
    value = a->readValue(&stamp);
    return stamp!=time_t(-1) && connected();
}

enum Op : uint8_t {
    Scan, Connect, Stop, Services, Chars, Descs, Read, Long, Blob, Multi, Write,
    WriteNr, Sub, Prepare, Execute, Cancel, Mtu, Dle, Unsupported
};

static bool readRemote(uint16_t h, Op op, unsigned offset, size_t chunk) {
    NimBLEAttValue value;
    if (!readValue(findAttribute(h),value) || offset>value.size()) return false;
    char data[127];
    do {
        size_t n = value.size()-offset;
        if (n>chunk) n=chunk;
        hexBytes(value.data()+offset,n,data);
        if (op==Read) OUT("VALUE %04X %s", unsigned(h), n ? data : "-");
        else OUT("CHUNK %04X %04X %s", unsigned(h), offset, data);
        offset += n;
    } while (op==Long && offset<value.size());
    return true;
}

static bool multi(char** args, unsigned count, size_t maxLen) {
    uint16_t ids[11];
    if (count<2 || count>11) return false;
    for (unsigned i=0; i<count; ++i)
        if (!parse16(args[i],ids[i]) || !ids[i]) return false;
    uint8_t bytes[63];
    size_t used=0;
    for (unsigned i=0; i<count && used<maxLen; ++i) {
        NimBLEAttValue value;
        if (!readValue(findAttribute(ids[i]),value)) return false;
        size_t n = value.size();
        if (n>maxLen-used) n=maxLen-used;
        if (n) memcpy(bytes+used,value.data(),n);
        used+=n;
    }
    char data[127];
    hexBytes(bytes,used,data);
    OUT("MULTI %s",data);
    return true;
}

// PREPARE stages serial fragments locally. EXECUTE uses one NimBLE write.
// The official library can retry a refused long write as a short write, so
// require a readable target and verify the complete result for long values.
static bool execute(size_t maxLen) {
    auto* attr = findAttribute(preparedHandle);
    const bool longValue = preparedSize>maxLen;
    Chr* c = client->getCharacteristic(preparedHandle);
    if (!attr || !connected() || (longValue && (!c || !c->canRead()))) return false;
    if (!attr->writeValue(prepared,preparedSize,true)) return false;
    if (c && c->canRead()) {
        NimBLEAttValue readback;
        return readValue(attr,readback) && readback.size()==preparedSize &&
               memcmp(readback.data(),prepared,preparedSize)==0;
    }
    return true;
}

static void gatt(Op op, char** args, unsigned count) {
    if (!connected()) { OUT("ERR GATT_CLOSED"); return; }
    if (op==Unsupported) { OUT("ERR UNSUPPORTED"); return; }
    if (prepared && op!=Execute && op!=Cancel && op!=Prepare) { OUT("ERR GATT_PREPARED"); return; }
    if (op==Dle && !count) {
        if (client->setDataLen(32)) OUT("OK DLE");
        else OUT("ERR DLE");
        return;
    }
    uint16_t effective = mtu();
    if (effective<23) { OUT("ERR MTU"); return; }
    if (effective>64) effective=64;
    uint16_t h=0, end=0;
    bool ok=false;
    if (op==Services && !count) ok=discover(0,0,false);
    else if (op==Mtu && !count) {
        // Automatic exchange is requested in connect().
        OUT("MTU %u",unsigned(effective));
        ok=true;
    } else if (op==Multi) ok=multi(args,count,effective-1);
    else if (op==Cancel && !count) {
        clearPrepared();
        ok=true;
    } else if (op==Execute && !count && prepared) {
        ok=execute(effective-3);
        clearPrepared();
        if (!ok) { OUT("ERR GATT_VERIFY"); return; }
    } else if (!count || !parse16(args[0],h) || !h) {
        OUT("ERR GATT_ARGS"); return;
    } else if ((op==Chars || op==Descs) && count==2 && parse16(args[1],end) && end>=h) {
        ok=discover(h,end,op==Descs);
    } else if (((op==Read || op==Long) && count==1) ||
                (op==Blob && count==2 && parse16(args[1],end) && end<=512)) {
        ok=readRemote(h,op,end,effective-1);
    } else if (op==Sub && count==2 && strlen(args[1])==1) {
        ok=subscribe(h,*args[1]);
    } else if ((op==Write || op==WriteNr) && count==2) {
        uint8_t bytes[61];
        int n=unhex(args[1],bytes,effective-3);
        if (n<1 || n>effective-3) { OUT("ERR GATT_ARGS"); return; }
        Attribute* a=findAttribute(h);
        ok=a && connected() && a->writeValue(bytes,size_t(n),op==Write);
    } else if (op==Prepare && count==3 && parse16(args[1],end)) {
        uint8_t bytes[18];
        int n=unhex(args[2],bytes,sizeof(bytes));
        if (n<1 || n>18 || end!=preparedSize || end+n>512 || (prepared && preparedHandle!=h)) {
            clearPrepared(); OUT("ERR GATT_ARGS"); return;
        }
        auto* next=static_cast<uint8_t*>(realloc(prepared,preparedSize+n));
        if (!next) { clearPrepared(); OUT("ERR MEMORY"); return; }
        prepared=next;
        preparedHandle=h;
        memcpy(prepared+preparedSize,bytes,n);
        preparedSize+=n;
        ok=true;
    } else {
        if (op==Prepare) clearPrepared();
        OUT("ERR GATT_ARGS"); return;
    }
    if (ok && connected()) OUT("OK GATT");
    else if (!connected()) OUT("ERR GATT_CLOSED");
    else OUT("ERR GATT");
}

static bool command(char* line) {
    char* start=strchr(line,' ');
    if (start) *start=0;
    Op op;
#define C86_IS(name) (!strcmp_P(line,PSTR(name)))
    if (C86_IS("SCAN")) op=Scan;
    else if (C86_IS("CONNECT")) op=Connect;
    else if (C86_IS("STOP") && busy()) op=Stop;
    else if (C86_IS("SERVICES")) op=Services;
    else if (C86_IS("CHARS")) op=Chars;
    else if (C86_IS("DESCS")) op=Descs;
    else if (C86_IS("READ")) op=Read;
    else if (C86_IS("READLONG")) op=Long;
    else if (C86_IS("BLOB")) op=Blob;
    else if (C86_IS("MULTI")) op=Multi;
    else if (C86_IS("WRITE")) op=Write;
    else if (C86_IS("WRITENR")) op=WriteNr;
    else if (C86_IS("SUB")) op=Sub;
    else if (C86_IS("PREPARE")) op=Prepare;
    else if (C86_IS("EXECUTE")) op=Execute;
    else if (C86_IS("CANCEL")) op=Cancel;
    else if (C86_IS("MTU") && busy()) op=Mtu;
    else if (C86_IS("DLE") && busy()) op=Dle;
    else if (C86_IS("INCLUDES") || C86_IS("SECONDARY")) op=Unsupported;
    else { if (start) *start=' '; return false; }
#undef C86_IS
    unsigned count=0;
    char* args[11];
    while (start) {
        ++start;
        if (count==11 || !*start || *start==' ') { OUT("ERR GATT_ARGS"); return true; }
        args[count++]=start;
        start=strchr(start,' ');
        if (start) *start=0;
    }
    if (op==Stop) {
        if (count) OUT("ERR COMMAND");
        else stop();
    } else if (op==Scan || op==Connect) {
        if (busy()) { OUT("ERR BUSY"); return true; }
        head=0; tail=0; dropped=0;
        if (op==Connect) {
            if (count!=2 || !parsePeer(args[0],args[1])) OUT("ERR CONNECT_ARGS");
            else dial();
        } else {
            // SCAN seconds [ACTIVE [MAC P|R]] [REPEAT]
            const bool repeat=count && !strcmp_P(args[count-1],PSTR("REPEAT"));
            if (repeat) --count;
            targeted=count==4;
            char* end=nullptr;
            unsigned long seconds=count ? strtoul(args[0],&end,10) : 0;
            if (seconds<1 || seconds>60 || *end || (count!=1 && count!=2 && count!=4) ||
                (count>=2 && strcmp_P(args[1],PSTR("ACTIVE"))) ||
                (targeted && !parsePeer(args[2],args[3]))) OUT("ERR SCAN_ARGS");
            else scan(seconds,count>1,repeat);
        }
    } else gatt(op,args,count);
    return true;
}
} // namespace central86
