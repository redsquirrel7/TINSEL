#include "framing.h"

namespace proto {

uint8_t additiveChecksum(const uint8_t* data, size_t len) {
  uint32_t sum = 0;
  for (size_t i = 0; i < len; ++i) sum += data[i];
  return (uint8_t)(sum & 0xFF);
}

Bytes withChecksum(const Bytes& payload) {
  Bytes out = payload;
  out.push_back(additiveChecksum(payload.data(), payload.size()));
  return out;
}

static Bytes singleFrame(const Bytes& payload, uint8_t seq, uint8_t cmd) {
  // 00 seq 80 00 <declaredLen16> <plen+1> <cmd> <payload>
  uint16_t declared = (uint16_t)payload.size();  // length_bias 0
  Bytes f;
  f.reserve(8 + payload.size());
  f.push_back(0x00);
  f.push_back(seq);
  f.push_back(0x80);
  f.push_back(0x00);
  f.push_back((uint8_t)(declared >> 8));
  f.push_back((uint8_t)(declared & 0xFF));
  f.push_back((uint8_t)(payload.size() + 1));
  f.push_back(cmd);
  f.insert(f.end(), payload.begin(), payload.end());
  return f;
}

std::vector<Bytes> wrapSegments(const Bytes& payload, uint8_t seq,
                                uint8_t cmd, uint16_t maxLen) {
  std::vector<Bytes> frames;
  const size_t total = payload.size();
  if (maxLen < 9) maxLen = 9;

  if (total <= (size_t)(maxLen - 8)) {
    frames.push_back(singleFrame(payload, seq, cmd));
    return frames;
  }

  const size_t first = (size_t)(maxLen - 8);
  // First frame: 40 seq 00 00 <total16> <maxLen-7> <cmd> <payload[:first]>
  {
    Bytes f;
    f.reserve(maxLen);
    f.push_back(0x40);
    f.push_back(seq);
    f.push_back(0x00);
    f.push_back(0x00);
    f.push_back((uint8_t)(total >> 8));
    f.push_back((uint8_t)(total & 0xFF));
    f.push_back((uint8_t)(maxLen - 7));
    f.push_back(cmd);
    f.insert(f.end(), payload.begin(), payload.begin() + first);
    frames.push_back(std::move(f));
  }

  const size_t step = (size_t)(maxLen - 5);
  size_t pos = first;
  uint16_t index = 1;
  while (pos < total) {
    size_t chunk = total - pos;
    if (chunk > step) chunk = step;
    pos += chunk;
    uint16_t marker = index;
    if (pos >= total) marker |= 0x8000;  // SEGMENT_LAST_FLAG
    Bytes f;
    f.reserve(5 + chunk);
    f.push_back(0x40);
    f.push_back(seq);
    f.push_back((uint8_t)(marker >> 8));
    f.push_back((uint8_t)(marker & 0xFF));
    f.push_back((uint8_t)chunk);
    f.insert(f.end(), payload.begin() + (pos - chunk), payload.begin() + pos);
    frames.push_back(std::move(f));
    ++index;
  }
  return frames;
}

}  // namespace proto
