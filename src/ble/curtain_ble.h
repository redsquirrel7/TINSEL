// BLE central for Surplife IOTBT curtains: scan, connect, and the ACK-gated
// transport the device needs. Written against the NimBLE-Arduino 1.4.x API.
#pragma once
#include <functional>
#include <string>
#include <vector>
#include "../protocol/curtain.h"

namespace ble {

struct Found {
  std::string addr;   // lower-case MAC
  std::string name;
  int rssi;
};

class CurtainBle {
 public:
  void begin();

  // Active scan for `seconds`; keeps IOTBT candidates (>= MIN_RSSI, allowlist
  // honoured), sorted strongest first. Returns the number kept.
  int scan(int seconds);
  const std::vector<Found>& results() const { return results_; }

  // Connect to `addr`, verify the lighting GATT profile, request the MTU,
  // subscribe to FF02 and read the C2 state. True if ready to receive.
  bool open(const std::string& addr);
  void close();
  bool connected() const;
  const proto::State& state() const { return state_; }
  int mtu() const { return mtu_; }

  // Send one command (segmented into FF01 writes). False on write failure.
  bool send(const proto::Command& cmd);
  // Run an upload (EA 01..04), waiting for each step's device reply. `progress`
  // is called with (stepsDone, stepsTotal) after each acked step.
  using Progress = std::function<void(int, int)>;
  bool upload(const std::vector<proto::UploadStep>& steps, uint32_t ackTimeoutMs = 4000,
              Progress progress = nullptr);

 private:
  bool writeFrames(const std::vector<proto::Bytes>& frames);
  bool waitAck(int step, uint16_t index, uint32_t timeoutMs);

  proto::SequenceCounter seq_;
  proto::State state_;
  int mtu_ = 0;
  std::vector<Found> results_;
};

}  // namespace ble
