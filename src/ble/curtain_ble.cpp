#include "curtain_ble.h"
#include <Arduino.h>
#include <NimBLEDevice.h>
#include <algorithm>
#include <cctype>
#include "../../include/config.h"

namespace ble {

// ---- notification plumbing ------------------------------------------------
struct Notif { uint8_t len; uint8_t data[64]; };
static QueueHandle_t gNotifQueue = nullptr;

static void notifyCb(NimBLERemoteCharacteristic*, uint8_t* data, size_t len, bool) {
  if (!gNotifQueue) return;
  Notif n;
  n.len = (uint8_t)(len > sizeof(n.data) ? sizeof(n.data) : len);
  memcpy(n.data, data, n.len);
  xQueueSend(gNotifQueue, &n, 0);  // runs in the NimBLE host task, not an ISR
}

static std::string lower(const std::string& s) {
  std::string o = s;
  std::transform(o.begin(), o.end(), o.begin(),
                 [](unsigned char c) { return (char)std::tolower(c); });
  return o;
}

// ---- static connection objects (one curtain at a time) --------------------
static NimBLEClient* gClient = nullptr;
static NimBLERemoteCharacteristic* gWrite = nullptr;
// Addresses of the kept candidates, parallel to results_ (same order), copied
// by value so they stay valid after the scan's results are cleared.
static std::vector<NimBLEAddress> gAddrs;

static bool nameIsCurtain(const std::string& name) {
  const std::string prefix = CURTAIN_NAME_PREFIX;
  return name.size() >= prefix.size() &&
         lower(name).compare(0, prefix.size(), lower(prefix)) == 0;
}

#if USE_ALLOWLIST
static bool allowed(const std::string& addr) {
  static const char* macs[] = ALLOWLIST_MACS;
  for (const char* m : macs) if (lower(addr) == lower(m)) return true;
  return false;
}
#endif

void CurtainBle::begin() {
  NimBLEDevice::init("TINSEL");
  NimBLEDevice::setPower(ESP_PWR_LVL_P9);
  NimBLEDevice::setMTU(REQUEST_MTU);
  if (!gNotifQueue) gNotifQueue = xQueueCreate(16, sizeof(Notif));
}

int CurtainBle::scan(int seconds) {
  results_.clear();
  gAddrs.clear();
  NimBLEScan* scan = NimBLEDevice::getScan();
  scan->setActiveScan(true);
  // Near-continuous scanning (window ~= interval) so a weak, infrequent curtain
  // advertisement at the edge of range is more likely to be caught.
  scan->setInterval(160);
  scan->setWindow(150);
  NimBLEScanResults found = scan->start(seconds, false);

  struct Cand { Found f; NimBLEAddress a; };
  std::vector<Cand> cands;
  for (int i = 0; i < (int)found.getCount(); ++i) {
    NimBLEAdvertisedDevice d = found.getDevice(i);
    std::string name = d.haveName() ? d.getName() : std::string();
    std::string addr = lower(d.getAddress().toString());
    int rssi = d.getRSSI();
    if (rssi < MIN_RSSI) continue;
    bool keep = nameIsCurtain(name);
#if USE_ALLOWLIST
    keep = keep && allowed(addr);
#endif
    if (!keep) continue;
    cands.push_back({Found{addr, name, rssi}, d.getAddress()});
  }
  std::sort(cands.begin(), cands.end(),
            [](const Cand& a, const Cand& b) { return a.f.rssi > b.f.rssi; });
  for (auto& c : cands) { results_.push_back(c.f); gAddrs.push_back(c.a); }

  scan->clearResults();
  return (int)results_.size();
}

bool CurtainBle::connected() const {
  return gClient && gClient->isConnected();
}

void CurtainBle::close() {
  if (gClient) {
    if (gClient->isConnected()) gClient->disconnect();
    NimBLEDevice::deleteClient(gClient);
    gClient = nullptr;
  }
  gWrite = nullptr;
  mtu_ = 0;
  state_ = proto::State{};
}

bool CurtainBle::open(const std::string& addr) {
  close();
  seq_.reset();

  // Find the address kept from the last scan so we connect with its own address
  // type (public/random) instead of guessing.
  int idx = -1;
  for (size_t i = 0; i < results_.size() && i < gAddrs.size(); ++i) {
    if (results_[i].addr == lower(addr)) { idx = (int)i; break; }
  }
  if (idx < 0) return false;

  gClient = NimBLEDevice::createClient();
  gClient->setConnectTimeout(8);
  // Tolerant connection params for weak links: 15-30 ms interval, no slave
  // latency, 5 s supervision timeout so a marginal signal survives the GATT
  // handshake and upload instead of dropping at the first missed packet.
  gClient->setConnectionParams(12, 24, 0, 500);
  if (!gClient->connect(gAddrs[idx])) { close(); return false; }

  NimBLERemoteService* svc = gClient->getService(NimBLEUUID((uint16_t)0xFFFF));
  if (!svc) { close(); return false; }
  gWrite = svc->getCharacteristic(NimBLEUUID((uint16_t)0xFF01));
  NimBLERemoteCharacteristic* notify = svc->getCharacteristic(NimBLEUUID((uint16_t)0xFF02));
  if (!gWrite || !notify ||
      (!gWrite->canWrite() && !gWrite->canWriteNoResponse())) {
    close(); return false;
  }
  if (!notify->canNotify() || !notify->subscribe(true, notifyCb)) { close(); return false; }

  mtu_ = gClient->getMTU();
  xQueueReset(gNotifQueue);

  // Query the C2 state and confirm this is really a curtain (product 0x00C2).
  if (!send(proto::stateQuery())) { close(); return false; }
  uint32_t deadline = millis() + 2000;
  Notif n;
  while ((int32_t)(deadline - millis()) > 0) {
    uint32_t wait = deadline - millis();
    if (xQueueReceive(gNotifQueue, &n, pdMS_TO_TICKS(wait)) != pdTRUE) break;
    proto::State s = proto::parseState(n.data, n.len);
    if (s.valid) {
      state_ = s;
      if (s.product != proto::PRODUCT_C2) { close(); return false; }
      return true;
    }
  }
  close();
  return false;
}

bool CurtainBle::writeFrames(const std::vector<proto::Bytes>& frames) {
  if (!gWrite || !connected()) return false;
  bool response = gWrite->canWrite() && !gWrite->canWriteNoResponse();
  for (size_t i = 0; i < frames.size(); ++i) {
    const proto::Bytes& f = frames[i];
    if (!gWrite->writeValue(f.data(), f.size(), response)) return false;
    if (i + 1 < frames.size()) delay(20);  // pacing gap between segments
  }
  return true;
}

bool CurtainBle::send(const proto::Command& cmd) {
  auto frames = proto::wrapSegments(cmd.payload, seq_.next(), cmd.cmdId, 182);
  return writeFrames(frames);
}

bool CurtainBle::waitAck(int step, uint16_t index, uint32_t timeoutMs) {
  uint32_t deadline = millis() + timeoutMs;
  Notif n;
  while ((int32_t)(deadline - millis()) > 0) {
    uint32_t wait = deadline - millis();
    if (xQueueReceive(gNotifQueue, &n, pdMS_TO_TICKS(wait)) != pdTRUE) break;
    uint8_t status; uint16_t idx;
    int s = proto::parseUploadReply(n.data, n.len, status, idx);
    if (s == 0) continue;            // state push or unrelated frame
    if (status != 0) return false;   // device rejected the step
    if (s == step && idx == index) return true;
    // a reply for another frame: keep waiting
  }
  return false;
}

bool CurtainBle::upload(const std::vector<proto::UploadStep>& steps, uint32_t ackTimeoutMs,
                        Progress progress) {
  if (!connected()) return false;
  xQueueReset(gNotifQueue);
  int total = (int)steps.size();
  int done = 0;
  for (const auto& step : steps) {
    auto frames = proto::wrapSegments(step.payload, seq_.next(), 0x0A, 182);
    if (!writeFrames(frames)) return false;
    if (step.acked) {
      int which = step.payload[1];  // EA xx
      uint16_t index = (which == 3) ? (uint16_t)((step.payload[2] << 8) | step.payload[3]) : 0;
      if (!waitAck(which, index, ackTimeoutMs)) return false;
    }
    if (progress) progress(++done, total);
  }
  return true;
}

}  // namespace ble
