#include "lz4_block.h"
#include <string.h>

namespace proto {

static const int MIN_MATCH = 4;
static const int LAST_LITERALS = 5;
static const int MFLIMIT = 12;
static const uint32_t MAX_OFFSET = 65535;

static const int HASH_LOG = 12;
static const int HASH_SIZE = 1 << HASH_LOG;

static inline uint32_t read32(const uint8_t* p) {
  uint32_t v;
  memcpy(&v, p, 4);
  return v;  // ESP32 is little-endian; value only used for hashing/compare
}

static inline uint32_t hash4(uint32_t v) {
  return (v * 2654435761u) >> (32 - HASH_LOG);
}

namespace {
struct Writer {
  uint8_t* dst;
  size_t cap;
  size_t pos = 0;
  bool ok = true;
  Writer(uint8_t* d, size_t c) : dst(d), cap(c) {}
  void put(uint8_t b) {
    if (pos < cap) dst[pos++] = b; else ok = false;
  }
  void putLen(int value) {  // extended length encoding (255,255,...,rem)
    while (value >= 255) { put(255); value -= 255; }
    put((uint8_t)value);
  }
  void emit(const uint8_t* lits, int litLen, int matchLen, uint32_t offset) {
    int tokenMatch = matchLen ? (matchLen - MIN_MATCH) : 0;
    uint8_t token = (uint8_t)(((litLen < 15 ? litLen : 15) << 4) |
                              (tokenMatch < 15 ? tokenMatch : 15));
    put(token);
    if (litLen >= 15) putLen(litLen - 15);
    for (int i = 0; i < litLen && ok; ++i) put(lits[i]);
    if (matchLen) {
      put((uint8_t)(offset & 0xFF));
      put((uint8_t)((offset >> 8) & 0xFF));
      if (matchLen - MIN_MATCH >= 15) putLen(matchLen - MIN_MATCH - 15);
    }
  }
};
}  // namespace

size_t lz4CompressBlock(const uint8_t* src, size_t srcLen,
                        uint8_t* dst, size_t dstCap) {
  Writer w{dst, dstCap};

  if (srcLen < (size_t)(MFLIMIT + 1)) {
    w.emit(src, (int)srcLen, 0, 0);
    return w.ok ? w.pos : 0;
  }

  static int32_t table[HASH_SIZE];
  for (int i = 0; i < HASH_SIZE; ++i) table[i] = -1;

  const size_t matchStartLimit = srcLen - MFLIMIT;      // inclusive
  const size_t matchEndLimit = srcLen - LAST_LITERALS;  // matches stop before
  size_t anchor = 0, pos = 0;

  while (pos <= matchStartLimit) {
    uint32_t seq = read32(src + pos);
    uint32_t h = hash4(seq);
    int32_t cand = table[h];
    table[h] = (int32_t)pos;

    if (cand < 0 || (pos - (size_t)cand) > MAX_OFFSET ||
        read32(src + cand) != seq) {
      ++pos;
      continue;
    }

    size_t end = pos + MIN_MATCH;
    size_t c = (size_t)cand + MIN_MATCH;
    while (end < matchEndLimit && src[end] == src[c]) { ++end; ++c; }

    w.emit(src + anchor, (int)(pos - anchor), (int)(end - pos),
           (uint32_t)(pos - (size_t)cand));
    if (!w.ok) return 0;
    pos = anchor = end;
  }

  w.emit(src + anchor, (int)(srcLen - anchor), 0, 0);
  return w.ok ? w.pos : 0;
}

}  // namespace proto
