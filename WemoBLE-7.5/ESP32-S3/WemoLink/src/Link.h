// Included by Observer.cpp after the lab addresses and UART state.
#pragma once
namespace linktest {
// NimBLE stores 128-bit UUIDs in little-endian byte order.
constexpr ble_uuid128_t serviceUuid=BLE_UUID128_INIT(
    0x01,0xd6,0x2c,0x05,0x83,0xdc,0xe9,0x91,0x54,0x4a,0xaf,0x35,0x01,0x00,0x56,0x82);
constexpr ble_uuid128_t valueUuid=BLE_UUID128_INIT(
    0x01,0xd6,0x2c,0x05,0x83,0xdc,0xe9,0x91,0x54,0x4a,0xaf,0x35,0x02,0x00,0x56,0x82);
constexpr uint16_t none=BLE_HS_CONN_HANDLE_NONE;
constexpr uint8_t alternateId[]={0x07,0xef,0xbe,0x66,0x82,0xc2};
constexpr uint32_t extendedHoldMs=25000, discoveryMs=7000;
constexpr uint32_t dialMs=7000, holdMs=6000, operationMs=4800, limitMs=14800;
constexpr uint8_t mtu=23;
enum class Step {Idle, Dial, Hold, Service, Characteristic, Initial, Write, Verify, Close, Discover, Update, Recheck,
                 Descriptor, EnableNotify, SendNotify, EnableIndicate, SendIndicate, Disable,
                 GapChars, ReadName, ReadAppearance, ReadCccd};
const char* const names[]={"IDLE","DIAL","HOLD","SERVICE","CHAR","INITIAL","WRITE","VERIFY","CLOSE","DISCOVER","UPDATE","RECHECK",
                           "DESCRIPTOR","ENABLE_NOTIFY","SEND_NOTIFY","ENABLE_INDICATE","SEND_INDICATE","DISABLE",
                           "GAP_CHARS","GAP_NAME","GAP_APPEARANCE","CCCD_READ"};
enum class Kind {Connected, Established, Down, Retry, Changed, Phy, Mtu, Dle, Bad, Service, Characteristic, Attribute, Found, ScanEnd, Descriptor, Push};
struct Event {
  Kind kind;
  uint32_t seq, ms;
  int rc=0;
  uint16_t conn=none, a=0, b=0, n=0;
  bool match=false;
  uint8_t data[mtu-1]{};
  uint16_t shortUuid=0;
};
struct Test {
  Step step=Step::Idle;
  uint32_t seq=0, start=0, connected=0, due=0, limit=0, nextPulse=0;
  uint16_t conn=none, low=0, high=0, value=0;
  char text[21]{};
  bool longMode=false;
  bool durable=false, alternate=false, first=false, updated=false, discovered=false;
  bool subscribe=false, ack=false, notified=false, indicated=false, unsubscribed=false;
  bool matrix=false;
  bool mobile=false;
  bool quick=false, endurance=false, cycling=false, inFlight=false;
  uint32_t epoch=0, startedAt=0, ackAt=0;
  unsigned cycles=0, started=0, late=0, retries=0, maxLag=0;
  int writeCode=-1,readCode=-1;
  esp_power_level_t requested=ESP_PWR_LVL_INVALID, prevDefault=ESP_PWR_LVL_INVALID, prevInit=ESP_PWR_LVL_INVALID;
  bool powerSaved=false, powerSet=false;
  unsigned powerChecks=0;
  unsigned changes=0, services=0, gapChars=0;
  unsigned seed=0, acks=0, reads=0, exact=0, bytes=0;
  uint16_t cccd=0;
  uint16_t newInterval=0, expectedInterval=48;
  uint32_t budget=limitMs, verifiedAt=0;
  bool diag=false, waiting=false, established=false, verified=false, held=false, stopped=false;
  int err=0;
} t;
QueueHandle_t queue;
std::atomic<bool> lost{false};
void init() {queue=xQueueCreate(24,sizeof(Event));}
bool busy() {return t.step!=Step::Idle;}
const char* phase() {return names[unsigned(t.step)];}
const char* mode() {
  if(t.quick)return "QUICK";
  if(t.endurance)return "ENDURE";
  if(t.requested==ESP_PWR_LVL_N15)return "WEAK";
  if(t.requested==ESP_PWR_LVL_N12)return "WEAK12";
  if(t.mobile)return "MOBILE";
  if(t.matrix)return "MATRIX";
  if(t.subscribe)return "SUBSCRIBE";
  if(t.newInterval==12)return "UPDATE15";
  return t.diag?"LINK":t.durable?"DURABLE":t.newInterval==60?"UPDATE75":t.newInterval?"UPDATE":t.longMode?"LONG":"CONNECT";
}
const uint8_t* localId() {return t.durable?alternateId:scanner;}
bool expired(uint32_t at) {return int32_t(millis()-at)>=0;}
void* tag() {return reinterpret_cast<void*>(uintptr_t(t.seq));}
Event event(Kind k, void* arg, uint16_t conn, int rc) {
  return Event{k,uint32_t(uintptr_t(arg)),uint32_t(millis()),rc,conn};
}
// Only copy data while the NimBLE callback owns it. All commands, state
// transitions, validation and printing run in the Arduino task.
int post(const Event& e) {
  if(xQueueSend(queue,&e,0)!=pdTRUE) lost=true;
  return 0;
}
int gapEvent(ble_gap_event* g,void* arg) {
  switch(g->type) {
    case BLE_GAP_EVENT_DISC: {
      const auto& d=g->disc;
      if(d.addr.type!=target.type||memcmp(d.addr.val,target.val,6)||
         d.event_type!=BLE_HCI_ADV_RPT_EVTYPE_ADV_IND)return 0;
      auto e=event(Kind::Found,arg,none,0);
      e.a=uint8_t(d.rssi);e.b=d.length_data;
      return post(e);
    }
    case BLE_GAP_EVENT_DISC_COMPLETE:
      return post(event(Kind::ScanEnd,arg,none,g->disc_complete.reason));
    case BLE_GAP_EVENT_CONNECT:
      return post(event(Kind::Connected,arg,g->connect.status?none:g->connect.conn_handle,g->connect.status));
    case BLE_GAP_EVENT_LINK_ESTAB:
      return post(event(Kind::Established,arg,g->link_estab.conn_handle,g->link_estab.status));
    case BLE_GAP_EVENT_DISCONNECT:
      return post(event(Kind::Down,arg,g->disconnect.conn.conn_handle,g->disconnect.reason));
#if MYNEWT_VAL(BLE_ENABLE_CONN_REATTEMPT)
    case BLE_GAP_EVENT_REATTEMPT_COUNT:
      return post(event(Kind::Retry,arg,g->reattempt_cnt.conn_handle,g->reattempt_cnt.count));
#endif
    case BLE_GAP_EVENT_CONN_UPDATE_REQ:
    case BLE_GAP_EVENT_L2CAP_UPDATE_REQ:
      return BLE_ERR_CONN_PARMS;
    case BLE_GAP_EVENT_CONN_UPDATE:
      return post(event(Kind::Changed,arg,g->conn_update.conn_handle,g->conn_update.status));
    case BLE_GAP_EVENT_NOTIFY_RX: {
      // Copy the bytes before NimBLE frees the mbuf. NimBLE generates the
      // ATT Handle Value Confirmation for indications, never for notifications.
      const auto& n=g->notify_rx;
      auto e=event(Kind::Push,arg,n.conn_handle,0);
      e.a=n.attr_handle;e.b=n.indication;
      e.rc=n.om?ble_hs_mbuf_to_flat(n.om,e.data,sizeof(e.data),&e.n):BLE_HS_EBADDATA;
      return post(e);
    }
    case BLE_GAP_EVENT_TERM_FAILURE:
      return post(event(Kind::Bad,arg,g->term_failure.conn_handle,g->term_failure.status));
    case BLE_GAP_EVENT_MTU: {
      auto e=event(Kind::Mtu,arg,g->mtu.conn_handle,0);
      e.a=g->mtu.value;e.b=g->mtu.channel_id;
      return post(e);
    }
    case BLE_GAP_EVENT_DATA_LEN_CHG: {
      auto e=event(Kind::Dle,arg,g->data_len_chg.conn_handle,0);
      e.a=g->data_len_chg.max_tx_octets;e.b=g->data_len_chg.max_rx_octets;
      return post(e);
    }
    case BLE_GAP_EVENT_PHY_UPDATE_COMPLETE: {
      auto e=event(Kind::Phy,arg,g->phy_updated.conn_handle,g->phy_updated.status);
      e.a=g->phy_updated.tx_phy;e.b=g->phy_updated.rx_phy;
      return post(e);
    }
    case BLE_GAP_EVENT_REPEAT_PAIRING: return BLE_GAP_REPEAT_PAIRING_IGNORE;
    case BLE_GAP_EVENT_PASSKEY_ACTION:
    case BLE_GAP_EVENT_ENC_CHANGE:
    case BLE_GAP_EVENT_PARING_COMPLETE:
      return post(event(Kind::Bad,arg,none,BLE_HS_EAUTHEN));
    default:return 0;
  }
}
int gotService(uint16_t conn,const ble_gatt_error* er,const ble_gatt_svc* svc,void* arg) {
  auto e=event(Kind::Service,arg,conn,er->status);
  e.a=er->att_handle;
  if(!e.rc && svc) {
    e.a=svc->start_handle;e.b=svc->end_handle;
    e.match=!ble_uuid_cmp(&svc->uuid.u,&serviceUuid.u);
    if(svc->uuid.u.type==BLE_UUID_TYPE_16)e.shortUuid=svc->uuid.u16.value;
  }
  return post(e);
}
int gotChar(uint16_t conn,const ble_gatt_error* er,const ble_gatt_chr* chr,void* arg) {
  auto e=event(Kind::Characteristic,arg,conn,er->status);
  e.a=er->att_handle;
  if(!e.rc && chr) {
    e.a=chr->def_handle;e.b=chr->val_handle;e.n=chr->properties;
    e.match=!ble_uuid_cmp(&chr->uuid.u,&valueUuid.u);
    if(chr->uuid.u.type==BLE_UUID_TYPE_16)e.shortUuid=chr->uuid.u16.value;
  }
  return post(e);
}
int gotDescriptor(uint16_t conn,const ble_gatt_error* er,uint16_t value,
                  const ble_gatt_dsc* d,void* arg) {
  auto e=event(Kind::Descriptor,arg,conn,er->status);
  e.a=er->att_handle;e.b=value;
  if(!e.rc&&d) {
    e.a=d->handle;
    e.match=ble_uuid_u16(&d->uuid.u)==0x2902;
  }
  return post(e);
}
int gotAttr(uint16_t conn,const ble_gatt_error* er,ble_gatt_attr* attr,void* arg) {
  auto e=event(Kind::Attribute,arg,conn,er->status);
  e.a=er->att_handle;
  if(!e.rc && attr) {
    e.a=attr->handle;
    if(attr->om) e.rc=ble_hs_mbuf_to_flat(attr->om,e.data,sizeof(e.data),&e.n);
  }
  return post(e);
}
void printHex(const void* p, size_t n) {
  const uint8_t* bytes=static_cast<const uint8_t*>(p);
  for(size_t j=0;j<n;j++) Serial0.printf("%02X",bytes[j]);
}
// These are nominal ESP32-S3 controller settings, not calibrated RF measurements.
constexpr auto initPower=ESP_BLE_ENHANCED_PWR_TYPE_INIT;
constexpr auto defaultPower=ESP_BLE_ENHANCED_PWR_TYPE_DEFAULT;
constexpr auto linkPower=ESP_BLE_ENHANCED_PWR_TYPE_CONN;
bool weak() {return t.requested!=ESP_PWR_LVL_INVALID;}
int nominal(esp_power_level_t p) {
  return p==ESP_PWR_LVL_P20?20:unsigned(p)<=unsigned(ESP_PWR_LVL_P18)?int(p)*3-24:127;
}
bool setPower(const char *scope,esp_ble_enhanced_power_type_t kind,uint16_t handle,esp_power_level_t want) {
  const auto rc=esp_ble_tx_power_set_enhanced(kind,handle,want);
  const auto read=esp_ble_tx_power_get_enhanced(kind,handle);
  const bool ok=rc==ESP_OK&&read==want;
  Serial0.printf("TXPOWER scope=%s handle=%u want_dbm=%d read_dbm=%d index=%u rc=%d ok=%u ms=%lu\n",
    scope,handle,nominal(want),nominal(read),unsigned(read),int(rc),unsigned(ok),(unsigned long)millis());
  return ok;
}
bool preparePower() {
  t.prevDefault=esp_ble_tx_power_get_enhanced(defaultPower,0);
  t.prevInit=esp_ble_tx_power_get_enhanced(initPower,0);
  Serial0.printf("TXPOWER scope=BEFORE default_dbm=%d init_dbm=%d want_dbm=%d\n",
    nominal(t.prevDefault),nominal(t.prevInit),nominal(t.requested));
  if(nominal(t.prevDefault)==127||nominal(t.prevInit)==127)return false;
  t.powerSaved=true;
  return setPower("DEFAULT",defaultPower,0,t.requested)&&setPower("INIT",initPower,0,t.requested);
}
bool verifyPower() {
  if(!t.mobile)return true;
  const auto read=esp_ble_tx_power_get_enhanced(linkPower,t.conn);
  const bool ok=weak()?t.powerSet&&read==t.requested:nominal(read)!=127;
  Serial0.printf("TXPOWER scope=CHECK handle=%u read_dbm=%d index=%u ok=%u connected_ms=%lu\n",
    t.conn,nominal(read),unsigned(read),unsigned(ok),(unsigned long)(millis()-t.connected));
  if(ok)++t.powerChecks;
  return ok||!weak(); // MOBILE is an unchanged-power reference.
}
void cycleValue(unsigned index) {
  snprintf(t.text,sizeof(t.text),"%c%04X%04X",t.quick?'Q':'E',t.seed,index);
}
// Only emit the bytes of a read that exactly matches our locally generated
// value. Never log an unexpected remote value.
void cycleReport(uint32_t end,const uint8_t* exactRead) {
  if(!t.inFlight)return;
  t.inFlight=false;
  const uint32_t offset=(t.started-1u)*1000u;
  const bool late=(end-t.epoch)>=offset+1000u;
  if(late)++t.late;
  Serial0.printf("CYCLE i=%u due=%lu start=%lu ack_ms=%lu finish=%lu wr=%d rd=%d equal=%u late=%u ms=%lu sent=%s read=%.*s\n",
    t.started,(unsigned long)offset,(unsigned long)(t.startedAt-t.epoch),
    t.writeCode==0?(unsigned long)(t.ackAt-t.epoch):0UL,(unsigned long)(end-t.epoch),
    t.writeCode,t.readCode,unsigned(exactRead!=nullptr),unsigned(late),(unsigned long)end,
    t.text,exactRead?9:1,exactRead?reinterpret_cast<const char*>(exactRead):"-");
}
void done(int rc) {
  if(esp_timer_is_active(guard)) esp_timer_stop(guard);
  if(!t.err) t.err=rc;
  if(t.cycles) {
    cycleReport(millis(),nullptr);
    const uint32_t span=t.cycling?millis()-t.epoch:0;
    Serial0.printf("%s SUMMARY cycles=%u started=%u acks=%u reads=%u exact=%u late=%u max_lag=%u retries=%u span_ms=%lu\n",
      mode(),t.cycles,t.started,t.acks,t.reads,t.exact,t.late,t.maxLag,t.retries,(unsigned long)span);
    const bool complete=t.established&&t.started==t.cycles&&t.acks==t.cycles&&
      t.reads==t.cycles&&t.exact==t.cycles&&!t.late&&
      (!t.endurance||(t.discovered&&t.held&&span>=t.cycles*1000u));
    if(!complete&&!t.err&&!t.stopped)t.err=t.late?BLE_HS_ETIMEOUT:BLE_HS_EBADDATA;
  }
  if(t.powerSaved) {
    // Connection power is scoped to the now-closed handle. Restore defaults
    // even after a failed dial, a cancelled test or a partial setup.
    const bool def=setPower("RESTORE_DEFAULT",defaultPower,0,t.prevDefault);
    const bool ini=setPower("RESTORE_INIT",initPower,0,t.prevInit);
    const bool restored=def&&ini;
    Serial0.printf("TXPOWER SUMMARY target_dbm=%d checks=%u restored=%u\n",
      nominal(t.requested),t.powerChecks,unsigned(restored));
    if(!restored) {if(!t.err)t.err=BLE_HS_EAPP;synced=false;}
    t.powerSaved=false;
  }
  if(t.alternate && synced.load()) {
    const int back=ble_hs_id_set_rnd(scanner);
    Serial0.printf("RESTORE local=C2:82:66:BE:EF:06 rc=%d\n",back);
    if(back) {if(!t.err)t.err=back;synced=false;}
    t.alternate=false;
  }
  const bool ok=!t.err&&!t.stopped&&(t.diag?t.held:t.verified)&&
       (!weak()||(t.powerSet&&t.powerChecks>=5))&&
       (!t.mobile||(t.held&&t.discovered&&t.changes==2&&t.expectedInterval==36))&&
       (!t.durable||(t.discovered&&t.held&&t.first))&&(!t.newInterval||(t.first&&t.updated))&&
       (!t.subscribe||(t.notified&&t.indicated&&t.unsubscribed))&&
       (!t.matrix||(t.acks==20&&t.reads==20&&t.exact==20&&t.bytes==210));
  if(t.matrix)Serial0.printf("MATRIX SUMMARY acks=%u reads=%u exact=%u bytes=%u total=20 elapsed=%lu\n",
    t.acks,t.reads,t.exact,t.bytes,(unsigned long)(millis()-t.start));
  if(t.mobile)Serial0.printf("MOBILE SUMMARY changes=%u db=%u first=%u final=%u held=%u interval=%u\n",
    t.changes,unsigned(t.discovered),unsigned(t.first),unsigned(t.verified),unsigned(t.held),t.expectedInterval);
  Serial0.printf("END mode=%s ok=%u verified=%u held=%u established=%u stopped=%u error=%d elapsed=%lu first=%u discovered=%u updated=%u notify=%u indicate=%u unsubscribed=%u\n",
    mode(),unsigned(ok),unsigned(t.verified),unsigned(t.held),unsigned(t.established),
    unsigned(t.stopped),t.err,(unsigned long)(millis()-t.start),
    unsigned(t.first),unsigned(t.discovered),unsigned(t.updated),
    unsigned(t.notified),unsigned(t.indicated),unsigned(t.unsubscribed));
  error=t.err;
  t.step=Step::Idle;
  status();
}
void closeLink(int rc) {
  if(rc && !t.err) {
    t.err=rc;
    Serial0.printf("ERR LINK phase=%s error=%d hex=0x%X ms=%lu\n",phase(),rc,unsigned(rc),(unsigned long)millis());
  }
  if(t.step==Step::Close) return;
  if(t.step==Step::Discover) {
    const int r=ble_gap_disc_active()?ble_gap_disc_cancel():0;
    if(r&&r!=BLE_HS_EALREADY) {Serial0.printf("ERR CANCEL rc=%d reboot=1\n",r);esp_restart();}
    done(rc);return;
  }
  t.step=Step::Close;
  t.waiting=false;
  int r=t.conn==none?ble_gap_conn_cancel():ble_gap_terminate(t.conn,BLE_ERR_REM_USER_CONN_TERM);
  Serial0.printf("CLOSE handle=%u rc=%d ms=%lu\n",t.conn,r,(unsigned long)millis());
  // Wait for DISCONNECT or the cancelled CONNECT callback. If the controller
  // stalls, the independent test watchdog resets this board to idle.
}
void stop() {t.stopped=true;closeLink(0);}
void step(Step s,uint32_t delayMs=150) {t.step=s;t.waiting=false;t.due=millis()+delayMs;}
void cyclesBegin() {
  t.cycling=true;
  t.epoch=millis();
  Serial0.printf("%s BEGIN cycles=%u period_ms=1000 handle=%u ms=%lu\n",
                 mode(),t.cycles,t.value,(unsigned long)t.epoch);
  t.step=Step::Write;t.waiting=false;t.due=t.epoch;
}
void handleCycle(const Event& e) {
  if(!t.inFlight||e.kind!=Kind::Attribute||e.conn!=t.conn||e.a!=t.value||e.rc) {
    const int rc=e.rc?e.rc:BLE_HS_EBADDATA;
    if(t.step==Step::Write)t.writeCode=rc;else t.readCode=rc;
    cycleReport(e.ms,nullptr);closeLink(rc);return;
  }
  if(t.step==Step::Write){
    t.ackAt=e.ms;t.writeCode=0;++t.acks;
    step(Step::Verify,0);
    return;
  }
  t.readCode=0;++t.reads;
  const bool same=e.n==9&&!memcmp(e.data,t.text,9);
  cycleReport(e.ms,same?e.data:nullptr);
  if(!same){closeLink(BLE_HS_EBADDATA);return;}
  ++t.exact;
  t.first=true;
  // Never derive a future deadline from the completion of a previous read.
  t.waiting=false;t.due=t.epoch+t.exact*1000u;
  if(t.exact==t.cycles) {
    t.verified=true;
    if(t.quick){closeLink(0);return;}
    t.step=Step::Hold;
  } else {
    cycleValue(t.exact+1);
    t.step=Step::Write;
  }
}
void prepareMatrixValue() {
  // This runs only before the first write and after an exact readback.
  // Each length uses a different leading letter, including after wraparound.
  const unsigned length=t.exact+1;
  for(unsigned i=0;i<length;i++)t.text[i]=char('A'+(t.seed+t.exact+7*i)%26u);
  t.text[length]=0;
}
bool checkConnection() {
  ble_gap_conn_desc d{};
  int rc=ble_gap_conn_find(t.conn,&d);
  if(rc){closeLink(rc);return false;}
  if(!verifyPower()){closeLink(BLE_HS_EAPP);return false;}
  const bool peer=d.peer_ota_addr.type==target.type&&!memcmp(d.peer_ota_addr.val,target.val,6);
  const bool local=d.our_ota_addr.type==BLE_ADDR_RANDOM&&!memcmp(d.our_ota_addr.val,localId(),6);
  const unsigned size=ble_att_mtu(t.conn);
  uint8_t tx=0,rx=0;
  const int pr=ble_gap_read_le_phy(t.conn,&tx,&rx);
  Serial0.printf("PARAM handle=%u local=%u peer=%u interval=%u latency=%u timeout=%u mtu=%u phy=%u/%u phy_rc=%d encrypted=%u\n",
    t.conn,unsigned(local),unsigned(peer),d.conn_itvl,d.conn_latency,d.supervision_timeout,size,tx,rx,pr,unsigned(d.sec_state.encrypted));
  if(!peer||!local||d.conn_itvl!=t.expectedInterval||d.conn_latency||d.supervision_timeout!=400||
      size!=mtu||(!pr&&(tx!=1||rx!=1))||d.sec_state.encrypted||d.role!=BLE_GAP_ROLE_MASTER) {
    closeLink(BLE_HS_EBADDATA);return false;
  }
  return true;
}
int dial() {
  ble_gap_conn_params p{};
  p.scan_itvl=p.scan_window=48;
  p.itvl_min=p.itvl_max=t.expectedInterval;
  p.latency=0;p.supervision_timeout=400;
  t.step=Step::Dial;t.waiting=true;t.limit=millis()+dialMs+500;
  return ble_gap_connect(BLE_OWN_ADDR_RANDOM,&target,dialMs,&p,gapEvent,tag());
}
void afterUpdate(int rc) {
  if(t.mobile) {
    if(rc){closeLink(rc);return;}
    t.expectedInterval=t.newInterval;
    if(!checkConnection())return;
    ++t.changes;
    Serial0.printf("MOBILE INTERVAL index=%u units=%u connected_ms=%lu\n",
                   t.changes,t.expectedInterval,(unsigned long)(millis()-t.connected));
    if(t.changes==1&&t.expectedInterval==6)step(Step::Service,60);
    else if(t.changes==2&&t.expectedInterval==36&&t.discovered) {
      t.updated=true;step(Step::Initial,150);
    } else closeLink(BLE_HS_EBADDATA);
    return;
  }
  if(rc) {
    if(!t.err)t.err=rc;
    Serial0.printf("ERR UPDATE error=%d ms=%lu\n",rc,(unsigned long)millis());
  } else t.expectedInterval=t.newInterval;
  if(!checkConnection())return;
  t.updated=rc==0;
  step(Step::Recheck,450);
}
void awaitPair() {
  // The Write Response and the matching server event can arrive in either
  // order. Keep a single deadline for both. Allow time for the confirmation.
  if(!t.ack)return;
  if(t.step==Step::SendNotify&&t.notified)step(Step::EnableIndicate,180);
  if(t.step==Step::SendIndicate&&t.indicated)step(Step::Disable,350);
}
void consume(const Event& e) {
  if(!busy()||e.seq!=t.seq) return;
  const unsigned long ms=e.ms;
  if(e.kind==Kind::Found || e.kind==Kind::ScanEnd) {
    if(t.step!=Step::Discover)return;
    if(e.kind==Kind::ScanEnd) {done(e.rc?e.rc:BLE_HS_ETIMEOUT);return;}
    const int cancel=ble_gap_disc_cancel();
    if(cancel&&cancel!=BLE_HS_EALREADY){closeLink(cancel);return;}
    t.discovered=true;
    const int r=dial();
    Serial0.printf("FOUND peer=C2:82:66:BE:EF:01 event=0 rssi=%d len=%u ms=%lu dial_rc=%d\n",
        int(int8_t(e.a)),e.b,ms,r);
    if(r)done(r);
    return;
  }
  if(e.kind==Kind::Connected) {
    Serial0.printf("CONNECTED handle=%u rc=%d ms=%lu\n",e.conn,e.rc,ms);
    if(e.rc) {done(t.stopped?0:e.rc);return;}
    t.conn=e.conn;t.connected=e.ms;
    if(t.step==Step::Close) {
      // A stop can race a connection that the controller just accepted.
      ble_gap_terminate(t.conn,BLE_ERR_REM_USER_CONN_TERM);return;
    }
    if(weak()) {
      t.powerSet=setPower("CONN",linkPower,t.conn,t.requested);
      if(!t.powerSet){closeLink(BLE_HS_EAPP);return;}
    }
    if(!checkConnection())return;
    t.nextPulse=t.connected+1000;
    if(t.quick){t.value=9;cyclesBegin();}
    else if(t.mobile)step(Step::Update,400);
    else step(t.diag?Step::Hold:Step::Service,t.diag?holdMs:300);
    return;
  }
  if(e.kind==Kind::Down) {
    const int hci=e.rc>=0x200&&e.rc<0x300?e.rc-0x200:-1;
    Serial0.printf("DISCONNECT handle=%u reason=%d hci=%d connected_ms=%lu ms=%lu\n",e.conn,e.rc,hci,
      t.conn!=none?(unsigned long)(e.ms-t.connected):0UL,ms);
    bool expected=t.step==Step::Close&&(hci==BLE_ERR_CONN_TERM_LOCAL||hci==BLE_ERR_REM_USER_CONN_TERM||!e.rc);
    done(expected||t.stopped?0:(e.rc?e.rc:BLE_HS_ENOTCONN));
    return;
  }
  if(e.kind==Kind::Established) {
    Serial0.printf("LINK_ESTAB handle=%u rc=%d ms=%lu\n",e.conn,e.rc,ms);
    if(!e.rc)t.established=true;
    else if(t.conn!=none)closeLink(e.rc);
    return;
  }
  if(e.kind==Kind::Retry) {
    if(e.rc>0&&unsigned(e.rc)>t.retries)t.retries=unsigned(e.rc);
    Serial0.printf("RETRY count=%d ms=%lu\n",e.rc,ms);
    return;
  }
  if(t.step==Step::Close)return;
  if(e.kind==Kind::Push) {
    if(t.cycles){closeLink(BLE_HS_EBADDATA);return;}
    const bool expected=t.subscribe && t.waiting && e.conn==t.conn && e.a==t.value &&
         (e.b?t.step==Step::SendIndicate:t.step==Step::SendNotify);
    const bool equal=expected&&!e.rc&&e.n==4&&!memcmp(t.text,e.data,4);
    Serial0.printf("%s handle=%u rc=%d len=%u raw=",e.b?"INDICATE":"NOTIFY",e.a,e.rc,e.n);
    if(!e.rc&&e.n<=sizeof(e.data))printHex(e.data,e.n);
    Serial0.printf(" expected=%u equal=%u ms=%lu\n",unsigned(expected),unsigned(equal),ms);
    if(!t.subscribe)return;
    if(!equal){closeLink(e.rc?e.rc:BLE_HS_EBADDATA);return;}
    if(e.b)t.indicated=true;else t.notified=true;
    awaitPair();
    return;
  }
  if(e.kind==Kind::Bad) {closeLink(e.rc?e.rc:BLE_HS_EUNKNOWN);return;}
  if(e.kind==Kind::Changed) {
    Serial0.printf("INTERVAL_RESULT handle=%u rc=%d ms=%lu\n",e.conn,e.rc,ms);
    if(t.conn!=none&&e.conn==t.conn) {
      if(t.step==Step::Update&&t.waiting)afterUpdate(e.rc);
      else checkConnection();
    }
    return;
  }
  if(e.kind==Kind::Dle || e.kind==Kind::Mtu || e.kind==Kind::Phy) {
    Serial0.printf("UPDATE what=%s a=%u b=%u rc=%d ms=%lu\n",e.kind==Kind::Dle?"DLE":e.kind==Kind::Mtu?"MTU":"PHY",e.a,e.b,e.rc,ms);
    if((e.kind==Kind::Mtu && e.a!=mtu)||(e.kind==Kind::Phy&&!e.rc&&(e.a!=1||e.b!=1))) closeLink(BLE_HS_EBADDATA);
    return;
  }
  if(!t.waiting || e.conn!=t.conn) {closeLink(BLE_HS_EAPP);return;}
  if(t.cycles&&(t.step==Step::Write||t.step==Step::Verify)){handleCycle(e);return;}
  Serial0.printf("GATT step=%s rc=%d handle=%u ms=%lu",phase(),e.rc,e.a,ms);
  if(e.rc && e.rc!=BLE_HS_EDONE) {Serial0.println();closeLink(e.rc);return;}
  if(e.kind==Kind::Service && t.step==Step::Service) {
    if(t.mobile)Serial0.printf(" uuid16=0x%04X",e.shortUuid);
    Serial0.printf(" end=%u match=%u\n",e.b,unsigned(e.match));
    if(t.mobile) {
      // The Wemos DB is fixed. Service 0x1801 occupies a single attribute
      // and therefore has no characteristic range to enumerate.
      if(e.rc==BLE_HS_EDONE) {
        if(t.services!=7)closeLink(BLE_HS_ENOENT);
        else step(Step::GapChars,45);
      } else {
        unsigned bit=0;
        if(e.shortUuid==0x1800&&e.a==1&&e.b==5)bit=1;
        if(e.shortUuid==0x1801&&e.a==6&&e.b==6)bit=2;
        if(e.match&&e.a==7&&e.b==10){bit=4;t.low=e.a;t.high=e.b;}
        if(!bit||(t.services&bit))closeLink(BLE_HS_EBADDATA);
        else t.services|=bit;
      }
      return;
    }
    if(e.rc==BLE_HS_EDONE) {
      if(!t.low) closeLink(BLE_HS_ENOENT); else step(Step::Characteristic,t.endurance?0:150);
    } else if(e.match) {
      if(!e.a||e.b<=e.a||t.low)closeLink(BLE_HS_EBADDATA);
      else {t.low=e.a;t.high=e.b;}
    }
    return;
  }
  if(t.mobile&&e.kind==Kind::Characteristic&&t.step==Step::GapChars) {
    Serial0.printf(" value_handle=%u properties=0x%02X uuid16=0x%04X\n",e.b,e.n,e.shortUuid);
    if(e.rc==BLE_HS_EDONE) {
      if(t.gapChars!=3)closeLink(BLE_HS_ENOENT);
      else step(Step::Characteristic,45);
    } else {
      unsigned bit=0;
      if(e.shortUuid==0x2a00&&e.a==2&&e.b==3)bit=1;
      if(e.shortUuid==0x2a01&&e.a==4&&e.b==5)bit=2;
      if(!bit||(t.gapChars&bit)||!(e.n&BLE_GATT_CHR_PROP_READ))closeLink(BLE_HS_EBADDATA);
      else t.gapChars|=bit;
    }
    return;
  }
  if(e.kind==Kind::Characteristic && t.step==Step::Characteristic) {
    Serial0.printf(" value_handle=%u properties=0x%02X match=%u\n",e.b,e.n,unsigned(e.match));
    if(e.rc==BLE_HS_EDONE) {
      if(!t.value || (t.subscribe && t.high<=t.value))closeLink(BLE_HS_ENOENT);
      else if(t.endurance){
        if(t.value!=9){closeLink(BLE_HS_EBADDATA);return;}
        t.discovered=true;cyclesBegin();
      }
      else if(t.mobile)step(Step::Descriptor,45);
      else step(t.subscribe?Step::Descriptor:Step::Initial);
    } else if(e.match) {
      if(t.mobile&&(e.a!=8||e.b!=9||e.n!=0x3e)){closeLink(BLE_HS_EBADDATA);return;}
      const unsigned props=BLE_GATT_CHR_PROP_READ|BLE_GATT_CHR_PROP_WRITE|
                           (t.subscribe?(BLE_GATT_CHR_PROP_NOTIFY|BLE_GATT_CHR_PROP_INDICATE):0);
      if(t.value||e.a<t.low||e.b<=e.a||e.b>t.high||(e.n&props)!=props)closeLink(BLE_HS_EBADDATA);
      else t.value=e.b;
    }
    return;
  }
  if(e.kind==Kind::Descriptor&&t.step==Step::Descriptor) {
    Serial0.printf(" value_handle=%u cccd_match=%u\n",e.b,unsigned(e.match));
    if(e.rc==BLE_HS_EDONE) {
      if(!t.cccd)closeLink(BLE_HS_ENOENT);
      else if(t.mobile)step(Step::ReadName,45);
      else step(Step::EnableNotify);
    } else if(e.match) {
      if(t.cccd||e.b!=t.value||e.a<=t.value||e.a>t.high)closeLink(BLE_HS_EBADDATA);
      else t.cccd=e.a;
    }
    return;
  }
  if(t.mobile&&(t.step==Step::ReadName||t.step==Step::ReadAppearance||t.step==Step::ReadCccd)) {
    Serial0.printf(" len=%u raw=",e.n);
    if(e.n<=sizeof(e.data))printHex(e.data,e.n);
    Serial0.println();
    if(e.kind!=Kind::Attribute||e.rc) {closeLink(BLE_HS_EBADDATA);return;}
    if(t.step==Step::ReadName&&e.a==3&&e.n==8&&!memcmp(e.data,"WEMO8266",8)) {
      step(Step::ReadAppearance,45);
    } else if(t.step==Step::ReadAppearance&&e.a==5&&e.n==2&&!e.data[0]&&!e.data[1]) {
      step(Step::ReadCccd,45);
    } else if(t.step==Step::ReadCccd&&e.a==10&&e.n==2&&!e.data[0]&&!e.data[1]) {
      t.discovered=true;
      Serial0.println("MOBILE DB services=3 characteristics=3 descriptors=1 attributes=10");
      t.newInterval=36;
      step(Step::Update,90);
    } else closeLink(BLE_HS_EBADDATA);
    return;
  }
  if(t.subscribe) {
    const bool sending=t.step==Step::SendNotify||t.step==Step::SendIndicate;
    if(e.kind!=Kind::Attribute||e.rc||e.a!=(sending?t.value:t.cccd)) {
      Serial0.println();closeLink(BLE_HS_EBADDATA);return;
    }
    Serial0.println(" ack=1");
    if(sending){t.ack=true;awaitPair();}
    else if(t.step==Step::EnableNotify)step(Step::SendNotify);
    else if(t.step==Step::EnableIndicate)step(Step::SendIndicate);
    else if(t.step==Step::Disable){t.unsubscribed=true;t.verified=t.notified&&t.indicated;closeLink(0);}
    else closeLink(BLE_HS_EAPP);
    return;
  }
  if(e.kind!=Kind::Attribute || e.rc || e.a!=t.value) {Serial0.println();closeLink(BLE_HS_EBADDATA);return;}
  if(t.step==Step::Write) {
    Serial0.println(" ack=1");
    if(t.matrix)++t.acks;
    step(Step::Verify);return;
  }
  const bool equal=e.n==strlen(t.text)&&!memcmp(t.text,e.data,e.n);
  Serial0.printf(" len=%u raw=",e.n);printHex(e.data,e.n);
  Serial0.printf(" equal=%u\n",unsigned(equal));
  if(t.matrix && t.step==Step::Initial) {
    if(equal) {++t.seed;prepareMatrixValue();}
    step(Step::Write);
  } else if(t.matrix && t.step==Step::Verify) {
    ++t.reads;
    const unsigned expected=t.exact+1;
    const bool pass=equal&&e.n==expected&&t.acks==expected&&t.reads==expected;
    Serial0.printf("MATRIX READ len=%u got=%u ack=%u equal=%u ms=%lu\n",
        expected,e.n,unsigned(t.acks==expected),unsigned(pass),ms);
    if(!pass){closeLink(BLE_HS_EBADDATA);return;}
    t.first=true;++t.exact;t.bytes+=e.n;
    if(t.exact==20) {t.verified=true;closeLink(0);return;}
    prepareMatrixValue();
    step(Step::Write);
  } else if(t.step==Step::Initial) {
    if(equal) {Serial0.println("ERR SAME_VALUE");closeLink(BLE_HS_EALREADY);}
    else step(Step::Write);
  } else if(t.step==Step::Verify && equal) {
    t.first=true;t.verifiedAt=e.ms;
    if(t.mobile) {
      t.nextPulse=millis()+1000;
      const uint32_t age=millis()-t.connected;
      step(Step::Hold,age<12000?12000-age:0);
      return;
    }
    if(t.durable) {
      t.nextPulse=millis()+1000;
      step(Step::Hold,extendedHoldMs);
      return;
    }
    if(t.newInterval) {step(Step::Update,300);return;}
    t.verified=true;closeLink(0);
  } else if(t.step==Step::Recheck && equal) {
    Serial0.printf("RECHECK after_ms=%lu connected_ms=%lu\n",(unsigned long)(e.ms-t.verifiedAt),(unsigned long)(e.ms-t.connected));
    if(!checkConnection())return;
    t.verified=true;closeLink(0);
  } else closeLink(BLE_HS_EBADDATA);
}
void poll() {
  Event e;
  while(queue&&xQueueReceive(queue,&e,0)==pdTRUE)consume(e);
  if(!busy())return;
  if(lost.exchange(false)) {closeLink(BLE_HS_ENOMEM_EVT);return;}
  if(!synced.load()) {done(BLE_HS_ENOTSYNCED);return;}
  if(t.step==Step::Close)return;
  if(expired(t.start+t.budget)||(t.waiting&&expired(t.limit))) {closeLink(BLE_HS_ETIMEOUT);return;}
  if(t.step==Step::Dial||t.waiting)return;
  if(t.step==Step::Hold && !t.endurance && expired(t.nextPulse)) {
    if(!verifyPower()){closeLink(BLE_HS_EAPP);return;}
    int8_t strength=127;
    int rc=ble_gap_conn_rssi(t.conn,&strength);
    Serial0.printf("HOLD connected_ms=%lu rssi=%d rc=%d\n",(unsigned long)(millis()-t.connected),int(strength),rc);
    t.nextPulse+=1000;
    if(rc==BLE_HS_ENOTCONN){closeLink(rc);return;}
  }
  if(!expired(t.due))return;
  if(t.step==Step::Hold) {
    if(t.endurance) {
      if(!checkConnection())return;
      t.held=true;closeLink(0);return;
    }
    t.held=true;
    if(!t.durable&&!t.mobile){closeLink(0);return;}
    if(!checkConnection())return;
    step(Step::Recheck,0);
  }
  t.waiting=true;
  t.limit=millis()+operationMs;
  int rc;
  if(!t.cycles||!t.cycling)Serial0.printf("START step=%s ms=%lu\n",phase(),(unsigned long)millis());
  switch(t.step) {
    // CONNECT uses a 7-byte Read By Group Type. LONG exercises the complete
    // 23-byte ATT MTU with both Find By Type Value and the 20-byte write.
    case Step::Service:
      rc=(t.longMode&&!t.mobile)?ble_gattc_disc_svc_by_uuid(t.conn,&serviceUuid.u,gotService,tag())
                   :ble_gattc_disc_all_svcs(t.conn,gotService,tag());
      break;
    case Step::GapChars: rc=ble_gattc_disc_all_chrs(t.conn,1,5,gotChar,tag());break;
    case Step::ReadName: rc=ble_gattc_read(t.conn,3,gotAttr,tag());break;
    case Step::ReadAppearance: rc=ble_gattc_read(t.conn,5,gotAttr,tag());break;
    case Step::ReadCccd: rc=ble_gattc_read(t.conn,t.cccd,gotAttr,tag());break;
    case Step::Characteristic: rc=ble_gattc_disc_all_chrs(t.conn,t.low,t.high,gotChar,tag());break;
    case Step::Descriptor: rc=ble_gattc_disc_all_dscs(t.conn,t.value,t.high,gotDescriptor,tag());break;
    case Step::EnableNotify: case Step::EnableIndicate: case Step::Disable: {
      const uint8_t value[]={uint8_t(t.step==Step::EnableNotify?1:t.step==Step::EnableIndicate?2:0),0};
      Serial0.printf("CCCD handle=%u raw=%02X00\n",t.cccd,value[0]);
      rc=ble_gattc_write_flat(t.conn,t.cccd,value,sizeof(value),gotAttr,tag());
      break;
    }
    case Step::SendNotify: case Step::SendIndicate:
      t.ack=false;
      t.text[0]=t.step==Step::SendNotify?'N':'I';
      Serial0.printf("ECHO handle=%u raw=",t.value);printHex(t.text,4);Serial0.println();
      rc=ble_gattc_write_flat(t.conn,t.value,t.text,4,gotAttr,tag());
      break;
    case Step::Initial: case Step::Verify: case Step::Recheck:
      rc=ble_gattc_read(t.conn,t.value,gotAttr,tag());break;
    case Step::Write:
      if(t.cycles) {
        t.startedAt=millis();
        const unsigned lag=t.startedAt-t.due;
        if(lag>t.maxLag)t.maxLag=lag;
        ++t.started;t.inFlight=true;t.writeCode=-1;t.readCode=-1;
      }
      if(t.matrix) {
        Serial0.printf("MATRIX WRITE len=%u raw=",t.exact+1);
        printHex(t.text,strlen(t.text));Serial0.println();
      }
      rc=ble_gattc_write_flat(t.conn,t.value,t.text,strlen(t.text),gotAttr,tag());break;
    case Step::Update: {
      ble_gap_upd_params p{};
      p.itvl_min=p.itvl_max=t.newInterval;
      p.latency=0;p.supervision_timeout=400;
      rc=ble_gap_update_params(t.conn,&p);
      Serial0.printf("INTERVAL_REQUEST from=%u to=%u latency=0 timeout=400 rc=%d ms=%lu\n",
                     t.expectedInterval,t.newInterval,rc,(unsigned long)millis());
      if(rc)afterUpdate(rc);
      return;
    }
    default: rc=BLE_HS_EAPP;
  }
  if(rc) {
    if(t.inFlight){
      if(t.step==Step::Write)t.writeCode=rc;else t.readCode=rc;
      cycleReport(millis(),nullptr);
    }
    closeLink(rc);
  }
}
void begin(const char* cmd,uint32_t seconds=0) {
  if(!synced.load()) {Serial0.println("ERR NOT_READY");return;}
  if(busy()||running||ble_gap_disc_active()||ble_gap_conn_active()||!ble_gap_conn_find_by_addr(&target,nullptr)) {
    Serial0.println("ERR BUSY");return;
  }
  uint32_t seq=t.seq+1;
  t=Test{};t.seq=seq;t.diag=!strcmp(cmd,"LINK");
  t.quick=!strcmp(cmd,"QUICK");
  t.endurance=!strcmp(cmd,"ENDURE");
  if(t.quick||t.endurance) {
    t.cycles=t.quick?1:seconds;
    t.expectedInterval=36;
    t.budget=t.quick?limitMs:t.cycles*1000u+24000u;
  }
  t.durable=!strncmp(cmd,"DURABLE",7);
  t.subscribe=!strcmp(cmd,"SUBSCRIBE");
  t.matrix=!strcmp(cmd,"MATRIX");
  if(!strncmp(cmd,"WEAK",4))t.requested=!strncmp(cmd,"WEAK12",6)?ESP_PWR_LVL_N12:ESP_PWR_LVL_N15;
  t.mobile=weak()||!strncmp(cmd,"MOBILE",6);
  if(t.mobile){t.expectedInterval=36;t.newInterval=6;}
  if(!strncmp(cmd,"UPDATE",6))t.newInterval=!strncmp(cmd,"UPDATE75",8)?60:!strncmp(cmd,"UPDATE15",8)?12:36;
  t.longMode=t.endurance||t.matrix||t.subscribe||t.durable||t.newInterval||!strncmp(cmd,"LONG",4);
  if(t.mobile)t.budget=24000;
  else if(t.durable)t.budget=48000;
  else if(t.matrix)t.budget=23000;
  else if(t.newInterval||t.subscribe)t.budget=21000;
  if(!t.diag) {
    const char* argument=strchr(cmd,' ');
    if(t.cycles){t.seed=unsigned(esp_random())&0xffffu;cycleValue(1);}
    else if(t.mobile&&!argument)snprintf(t.text,sizeof(t.text),"PUB-%08X",unsigned(esp_random()));
    else if(t.matrix){t.seed=esp_random()%26u;prepareMatrixValue();}
    else if(t.subscribe)snprintf(t.text,sizeof(t.text),"N%03X",unsigned(esp_random()&0xfffu));
    else if(!strcmp(cmd,"CONNECT"))snprintf(t.text,sizeof(t.text),"%04X",unsigned(esp_random()&0xffffu));
    else if(t.longMode && !argument) {
      snprintf(t.text,sizeof(t.text),"%08X%08X%04X",unsigned(esp_random()),unsigned(esp_random()),unsigned(esp_random()&0xffffu));
    }
    else {
      if(!argument){Serial0.println("ERR INPUT");return;}
      const char* value=argument+1;
      size_t n=strlen(value);
      if(t.mobile?(!n||n>20):t.longMode?n!=20:(!n||n>5)){Serial0.println("ERR INPUT");return;}
      memcpy(t.text,value,n+1);
    }
  }
  int rc=ble_att_set_preferred_mtu(mtu);
  if(rc) {Serial0.printf("ERR MTU error=%d\n",rc);return;}
  const int phy=ble_gap_set_prefered_default_le_phy(BLE_GAP_LE_PHY_1M_MASK,BLE_GAP_LE_PHY_1M_MASK);
  const int dle=ble_gap_write_sugg_def_data_len(27,328);
  lost=false;error=0;t.start=millis();
  rc=esp_timer_start_once(guard,(t.budget+5000)*1000ULL);
  if(!rc&&weak()&&!preparePower()){done(BLE_HS_EAPP);return;}
  if(!rc&&t.durable) {
    rc=ble_hs_id_set_rnd(alternateId);
    if(!rc) {
      t.alternate=true;
      t.step=Step::Discover;t.waiting=true;t.limit=t.start+discoveryMs+500;
      ble_gap_disc_params p{};
      p.passive=1;p.filter_policy=BLE_HCI_SCAN_FILT_USE_WL;
      p.itvl=p.window=48;
      rc=ble_gap_disc(BLE_OWN_ADDR_RANDOM,discoveryMs,&p,gapEvent,tag());
    }
  } else if(!rc)rc=dial();
  if(rc) {Serial0.printf("ERR CONNECT error=%d\n",rc);done(rc);return;}
  Serial0.printf("OK %s peer=C2:82:66:BE:EF:01 local=C2:82:66:BE:EF:%02X interval=%u latency=0 timeout=400 mtu=23 phy_rc=%d dle_rc=%d ms=%lu raw=",
    mode(),localId()[0],t.expectedInterval,phy,dle,(unsigned long)t.start);
  printHex(t.text,strlen(t.text));Serial0.println();
}
} // namespace linktest
