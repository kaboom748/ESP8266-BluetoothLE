// ESP32-S3, Arduino-ESP32 3.3.12. No discovery or connection on startup.
#include "Observer.h"
#include <Arduino.h>
#include <esp32-hal-alloc-ble-mem.h>
#include <esp_timer.h>
#include <esp_bt.h>
#include <esp_random.h>
#include <atomic>
#include <cstring>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#if !CONFIG_IDF_TARGET_ESP32S3 || !CONFIG_BT_NIMBLE_ENABLED
#error Select ESP32S3 Dev Module with Arduino-ESP32 3.3.12.
#endif
#include <nimble/nimble_port.h>
#include <nimble/nimble_port_freertos.h>
#include <nimble/hci_common.h>
#include <host/ble_hs.h>
#include <host/ble_gap.h>
#include <host/ble_hs_id.h>

namespace {
// In NimBLE addresses are least significant byte first.
constexpr ble_addr_t target{BLE_ADDR_RANDOM,{0x01,0xef,0xbe,0x66,0x82,0xc2}};
constexpr uint8_t scanner[] = {0x06,0xef,0xbe,0x66,0x82,0xc2};
struct Record {
  uint32_t ms, count;
  uint8_t event, length, raw[31];
  int8_t rssi;
  bool repeat;
};
QueueHandle_t records;
esp_timer_handle_t guard;
std::atomic<bool> synced{false};
std::atomic<int> reason{-1}, error{0};
std::atomic<uint32_t> count{0}, adv{0}, scanind{0}, rsp{0}, dupAdv{0}, dupRsp{0}, dropped{0};
Record previous[2];
bool running, active;
uint32_t deadline, sliceMs, starts;
void status();
#include "Link.h"

void fail(int rc) {
  synced=false;
  error=rc;
  reason=rc;
}
void onSync() {
  // Require a controller-side accept list even in passive mode. Fail closed.
  int rc=ble_hs_id_set_rnd(scanner);
  if (!rc) rc=ble_gap_wl_set(&target,1);
  if (rc) fail(rc);
  else { error=0; synced=true; }
}
int gap(ble_gap_event *e, void*) {
  if (e->type == BLE_GAP_EVENT_DISC_COMPLETE) {
    reason=e->disc_complete.reason;
    return 0;
  }
  if (e->type != BLE_GAP_EVENT_DISC) return 0;
  const auto &d=e->disc;
  if (d.addr.type!=target.type || memcmp(d.addr.val,target.val,6)) return 0;
  Record r{};
  if (d.length_data>sizeof(r.raw) || (d.length_data && !d.data)) return 0;
  r.ms=millis();
  r.count=++count;
  r.event=d.event_type;
  r.length=d.length_data;
  r.rssi=d.rssi;
  if (r.length) memcpy(r.raw,d.data,r.length);
  const bool response=r.event==BLE_HCI_ADV_RPT_EVTYPE_SCAN_RSP;
  Record &p=previous[response];
  r.repeat=p.count && p.event==r.event && p.length==r.length && !memcmp(p.raw,r.raw,r.length);
  p=r;
  if (response) {
    ++rsp;
    if (r.repeat) ++dupRsp;
  } else {
    ++adv;
    if (r.event==BLE_HCI_ADV_RPT_EVTYPE_SCAN_IND) ++scanind;
    if (r.repeat) ++dupAdv;
  }
  if (xQueueSend(records,&r,0)!=pdTRUE) ++dropped;
  return 0;
}
void host(void*) {
  nimble_port_run();
  nimble_port_freertos_deinit();
}
void status() {
  Serial0.printf("STATUS board=ESP32S3 stack=NimBLE fw=ACTIVE7 ready=%u scan=%u active=%u error=%d count=%lu adv=%lu scanind=%lu rsp=%lu dup_adv=%lu dup_rsp=%lu drop=%lu starts=%lu ms=%lu link=%u phase=%s long_cap=20 rev=7.5 durable=1 update=1 subscribe=1 update15=1 matrix=1 mobile=1 weak=1 weak12=1 quick=1 endure=1\n",
      unsigned(synced.load()),unsigned(running),unsigned(running && active),error.load(),
      (unsigned long)count.load(),(unsigned long)adv.load(),(unsigned long)scanind.load(),
      (unsigned long)rsp.load(),(unsigned long)dupAdv.load(),(unsigned long)dupRsp.load(),
      (unsigned long)dropped.load(),(unsigned long)starts,(unsigned long)millis(),
      unsigned(linktest::busy()),linktest::phase());
}
void drain() {
  Record r;
  while (records && xQueueReceive(records,&r,0)==pdTRUE) {
    char hex[63]{};
    for (unsigned i=0;i<r.length;++i) {
      const char *digits="0123456789ABCDEF";
      hex[i*2]=digits[r.raw[i]>>4];
      hex[i*2+1]=digits[r.raw[i]&15];
    }
    Serial0.printf("%s ms=%lu count=%lu addr=C2:82:66:BE:EF:01 type=1 event=%u rssi=%d dup=%u len=%u raw=%s\n",
        r.event==BLE_HCI_ADV_RPT_EVTYPE_SCAN_RSP ? "SCAN_RSP" : "ADV",
        (unsigned long)r.ms,(unsigned long)r.count,r.event,r.rssi,unsigned(r.repeat),r.length,hex);
  }
}
int discover(uint32_t remaining) {
  ble_gap_disc_params p{};
  p.passive=!active;
  p.filter_policy=BLE_HCI_SCAN_FILT_USE_WL;
  p.filter_duplicates=0;
  p.itvl=p.window=48; // 30 ms per channel
  reason=-1;
  const uint32_t duration=sliceMs && sliceMs<remaining ? sliceMs : remaining;
  int rc=ble_gap_disc(BLE_OWN_ADDR_RANDOM,duration,&p,gap,nullptr);
  if (!rc) ++starts;
  return rc;
}
void finish(int rc) {
  if (ble_hs_synced() && ble_gap_disc_active()) {
    int stop=ble_gap_disc_cancel();
    if (stop && stop!=BLE_HS_EALREADY) {
      Serial0.printf("ERR CANCEL error=%d reboot=1\n",stop);
      esp_restart();
    }
  }
  if (esp_timer_is_active(guard)) esp_timer_stop(guard);
  running=false;
  error=rc;
  drain();
  Serial0.printf("END error=%d\n",rc);
  status();
}
void service() {
  if (!running) return;
  int rc=reason.load();
  const int32_t remaining=int32_t(deadline-millis());
  if (!synced.load()) { finish(error.load()); return; }
  if (rc>=0 && rc && rc!=BLE_HS_ETIMEOUT) { finish(rc); return; }
  if (remaining<=0) { finish(0); return; }
  if (rc<0) return;
  if (!sliceMs || remaining<20) { finish(0); return; }
  rc=discover(uint32_t(remaining));
  if (rc) finish(rc);
}
bool number(const char *&s, uint32_t &v, uint32_t maximum) {
  if (*s<'1' || *s>'9') return false;
  v=0;
  while (*s>='0' && *s<='9') {
    v=10*v+(*s++-'0');
    if (v>maximum) return false;
  }
  return true;
}
void command(const char *s) {
  if (!strcmp(s,"STATUS")) { status(); return; }
  if (!strcmp(s,"STOP")) {
    Serial0.printf("OK STOP scan=%u link=%u\n",unsigned(running),unsigned(linktest::busy()));
    if (linktest::busy()) linktest::stop();
    if (running) finish(0);
    return;
  }
  if (linktest::busy()) { Serial0.println("ERR BUSY"); return; }
  if (!strcmp(s,"ENDURE") || !strncmp(s,"ENDURE ",7)) {
    const char *secs=s+6;
    uint32_t n=1800;
    if (*secs && (*secs++!=' ' || !number(secs,n,1800) || *secs || n<30)) {
      Serial0.println("ERR INPUT");return;
    }
    linktest::begin("ENDURE",n);
    return;
  }
  if (!strcmp(s,"LINK") || !strcmp(s,"CONNECT") || !strncmp(s,"CONNECT ",8)
      || !strcmp(s,"QUICK")
      || !strcmp(s,"LONG") || !strncmp(s,"LONG ",5)
      || !strcmp(s,"DURABLE") || !strncmp(s,"DURABLE ",8)
      || !strcmp(s,"SUBSCRIBE")
      || !strcmp(s,"MATRIX")
      || !strcmp(s,"MOBILE") || !strncmp(s,"MOBILE ",7)
      || !strcmp(s,"WEAK") || !strncmp(s,"WEAK ",5)
      || !strcmp(s,"WEAK12") || !strncmp(s,"WEAK12 ",7)
      || !strcmp(s,"UPDATE15") || !strncmp(s,"UPDATE15 ",9)
      || !strcmp(s,"UPDATE") || !strncmp(s,"UPDATE ",7)
      || !strcmp(s,"UPDATE75") || !strncmp(s,"UPDATE75 ",9)) {
    linktest::begin(s);
    return;
  }
  const bool send=!strncmp(s,"ACTIVE ",7);
  if (!send && strncmp(s,"PASSIVE ",8)) { Serial0.println("ERR COMMAND"); return; }
  s+=send?7:8;
  uint32_t seconds, slice=0;
  if (!number(s,seconds,30) || (*s && (*s++!=' ' || !number(s,slice,1000) || slice<100 || *s))) {
    Serial0.println("ERR INPUT");
    return;
  }
  if (!synced.load()) { Serial0.println("ERR NOT_READY"); return; }
  if (running || ble_gap_disc_active()) { Serial0.println("ERR BUSY"); return; }
  count=adv=scanind=rsp=dupAdv=dupRsp=dropped=0;
  memset(previous,0,sizeof previous);
  starts=0;
  active=send;
  sliceMs=slice;
  error=0;
  deadline=millis()+seconds*1000u;
  int rc=esp_timer_start_once(guard,(seconds+2)*1000000ULL);
  if (!rc) rc=discover(seconds*1000);
  if (rc) { finish(rc); return; }
  running=true;
  Serial0.printf("OK %s seconds=%lu slice_ms=%lu scanner=C2:82:66:BE:EF:06 ms=%lu\n",
      active?"ACTIVE":"PASSIVE",(unsigned long)seconds,(unsigned long)slice,(unsigned long)millis());
}
}
void observerInit() {
  records=xQueueCreate(64,sizeof(Record));
  linktest::init();
  esp_timer_create_args_t args{};
  args.name="scanGuard";
  args.callback=[](void*) { esp_restart(); };
  int rc=records && linktest::queue?esp_timer_create(&args,&guard):-2;
  if (!rc) rc=nimble_port_init();
  if (rc) { fail(rc); return; }
  ble_hs_cfg.sync_cb=onSync;
  ble_hs_cfg.reset_cb=fail;
  ble_hs_cfg.sm_bonding=0;
  ble_hs_cfg.sm_mitm=0;
  ble_hs_cfg.sm_our_key_dist=0;
  ble_hs_cfg.sm_their_key_dist=0;
  nimble_port_freertos_init(host);
}
void observerPoll() {
  static char cmd[40];
  static bool malformed=false;
  static size_t length=0;
  static int ready=-1;
  service();
  linktest::poll();
  if (int(synced.load())!=ready) { ready=synced.load(); status(); }
  drain();
  for (int budget=64;budget && Serial0.available();--budget) {
    int c=Serial0.read();
    if (c=='\n' || c=='\r') {
      cmd[length]=0;
      if (malformed) Serial0.println("ERR INPUT");
      else if (length) command(cmd);
      length=0;
      malformed=false;
    } else if (c>=32 && c<=126 && length<sizeof(cmd)-1) cmd[length++]=char(c);
    else malformed=true;
  }
}
