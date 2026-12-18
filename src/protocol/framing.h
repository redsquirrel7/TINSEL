// MagicHome2 BLE transport framing for Surplife IOTBT curtains.
// Ported from ha-surplife-ble core/framing.py (wrap_magichome / segments).
#pragma once
#include <stdint.h>
#include <vector>

namespace proto {

using Bytes = std::vector<uint8_t>;

// Low byte of the additive (sum8) LEDENET checksum.
uint8_t additiveChecksum(const uint8_t* data, size_t len);

// Append a sum8 checksum byte (used by the 3B power/color commands).
Bytes withChecksum(const Bytes& payload);

// Monotonic 8-bit packet sequence shared by every frame of one connection.
class SequenceCounter {
 public:
  uint8_t next() { value_ = (uint8_t)((value_ + 1) & 0xFF); return value_; }
  void reset() { value_ = 0; }
 private:
  uint8_t value_ = 0;
};

// Wrap an inner command payload, splitting into transport segments when it is
// longer than one frame. `maxLen` is the largest single BLE write (ATT MTU - 4;
// the app uses 182 by default). `cmdFamily` is 0x0A for most commands, 0x0B for
// the 3B power/color commands. Every returned frame carries the same `sequence`.
//
//  - payload <= maxLen-8  -> one frame:
//      00 seq 80 00 <len16> <plen+1> <cmd> <payload>
//  - otherwise first frame:
//      40 seq 00 00 <total16> <maxLen-7> <cmd> <payload[:maxLen-8]>
//    then: 40 seq <idx16> <chunkLen> <chunk>   (idx from 1, last has bit15 set)
std::vector<Bytes> wrapSegments(const Bytes& payload, uint8_t sequence,
                                uint8_t cmdFamily = 0x0A, uint16_t maxLen = 182);

}  // namespace proto
