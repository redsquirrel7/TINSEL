#include "curtain.h"
#include "glyphs.h"
#include "lz4_block.h"
#include <math.h>
#include <string.h>

namespace proto {

// --- color helpers ---------------------------------------------------------
static void rgbToHsv(uint8_t r, uint8_t g, uint8_t b,
                     float& h, float& s, float& v) {
  float rf = r / 255.0f, gf = g / 255.0f, bf = b / 255.0f;
  float mx = fmaxf(rf, fmaxf(gf, bf));
  float mn = fminf(rf, fminf(gf, bf));
  v = mx;
  float d = mx - mn;
  s = (mx == 0.0f) ? 0.0f : d / mx;
  if (d == 0.0f) { h = 0.0f; return; }
  if (mx == rf)      h = fmodf((gf - bf) / d, 6.0f);
  else if (mx == gf) h = (bf - rf) / d + 2.0f;
  else               h = (rf - gf) / d + 4.0f;
  h /= 6.0f;
  if (h < 0) h += 1.0f;
}

static inline int iround(float x) { return (int)lroundf(x); }

uint16_t pixelHsv16(uint8_t r, uint8_t g, uint8_t b) {
  float h, s, v; rgbToHsv(r, g, b, h, s, v);
  int hue = ((iround(h * 360.0f)) % 360 + 360) % 360;
  int sat = iround(s * 100.0f);
  int val = iround(v * 100.0f);
  int hueBits = hue * 120 / 360;
  int satBits = sat * 15 / 100;
  int valBits = val * 31 / 100;
  return (uint16_t)(((hueBits & 0x7F) << 9) | ((satBits & 0x0F) << 5) | (valBits & 0x1F));
}

uint16_t colorWord(uint8_t r, uint8_t g, uint8_t b) {
  if (r == 255 && g == 0 && b == 0) return 0x0064;  // verified red preset
  if (r == 0 && g == 255 && b == 0) return 0x3be4;  // verified green preset
  float h, s, v; rgbToHsv(r, g, b, h, s, v);
  int hue = ((iround(h * 360.0f)) % 360 + 360) % 360;
  int sat = iround(s * 100.0f);
  return (uint16_t)(((hue & 0x1FF) << 7) | (sat & 0x7F));
}

// --- basic commands --------------------------------------------------------
Command stateQuery() {
  return {Bytes{0xEA, 0x81, 0x8A, 0x8B}, 0x0A};
}

Command power(bool on) {
  Bytes inner{0x3B, (uint8_t)(on ? 0x23 : 0x24), 0, 0, 0, 0, 0, 0, 0, 0, 0x32, 0, 0};
  return {withChecksum(inner), 0x0B};
}

Command colorRgb(uint8_t r, uint8_t g, uint8_t b, uint8_t brightness) {
  if (brightness > 100) brightness = 100;
  float h, s, v; rgbToHsv(r, g, b, h, s, v);
  int hue = ((iround(h * 360.0f)) % 360 + 360) % 360;
  int sat = iround(s * 100.0f);
  uint16_t packed = (uint16_t)((hue << 7) | (sat & 0x7F));
  Bytes inner{0x3B, 0xA1, (uint8_t)(packed >> 8), (uint8_t)(packed & 0xFF),
              brightness, 0, 0, 0, 0, 0, 0, 0};
  return {withChecksum(inner), 0x0B};
}

Command effect(uint8_t id, uint8_t speed, uint8_t brightness) {
  if (speed > 100) speed = 100;
  if (brightness > 100) brightness = 100;
  return {Bytes{0xE0, 0x02, 0x00, id, speed, brightness}, 0x0A};
}

Command play(uint8_t mode, uint8_t speed, uint8_t brightness) {
  if (speed > 100) speed = 100;
  if (brightness > 100) brightness = 100;
  return {Bytes{0xE2, 0x09, mode, speed, brightness, 0x00}, 0x0A};
}

// --- native text -----------------------------------------------------------
bool buildTextBitmap(const char* message, RGB color, Command& out) {
  size_t n = strlen(message);
  if (n == 0 || n > 30) return false;
  uint16_t word = colorWord(color.r, color.g, color.b);
  Bytes p{0xE2, 0x04, 0x00, 0x00};
  for (size_t i = 0; i < n; ++i) {
    uint8_t g[12];
    if (!glyph12(message[i], g)) return false;
    p.push_back(0x0C);
    p.insert(p.end(), g, g + 12);
    p.push_back((uint8_t)(word >> 8));
    p.push_back((uint8_t)(word & 0xFF));
  }
  out = {std::move(p), 0x0A};
  return true;
}

Command buildTextPlayback(uint8_t speed, uint8_t brightness, uint8_t animation) {
  if (speed > 100) speed = 100;
  if (brightness < 1) brightness = 1;
  if (brightness > 100) brightness = 100;
  if (animation > 5) animation = 2;
  // base: e2 05 ff 00 00 00 00 00 00 00 00 00 00 1e 32 50 02
  Bytes p{0xE2, 0x05, 0xFF, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0x1E, 0x32, 0x50, 0x02};
  p[13] = speed;
  p[14] = brightness;
  p[15] = animation;
  return {std::move(p), 0x0A};
}

// --- animation upload ------------------------------------------------------
void imageToBufferOrder(const RGB* rowMajor, RGB* bufferOut) {
  // buffer index = column*16 + row ; column = x, row = y (controller left)
  for (int y = 0; y < GRID; ++y)
    for (int x = 0; x < GRID; ++x)
      bufferOut[x * GRID + y] = rowMajor[y * GRID + x];
}

void frameBlob(const RGB* buf, uint8_t out[BYTES_PER_FRAME]) {
  for (int i = 0; i < PIXELS; ++i) {
    uint16_t w = pixelHsv16(buf[i].r, buf[i].g, buf[i].b);
    out[i * 2] = (uint8_t)(w >> 8);
    out[i * 2 + 1] = (uint8_t)(w & 0xFF);
  }
}

static Bytes uploadHeader(int frameCount) {
  uint32_t total = (uint32_t)BYTES_PER_FRAME * frameCount;
  Bytes h{0xEA, 0x01, 0x01};
  h.push_back((uint8_t)(total >> 24)); h.push_back((uint8_t)(total >> 16));
  h.push_back((uint8_t)(total >> 8));  h.push_back((uint8_t)(total));
  for (int i = 0; i < 16; ++i) h.push_back(0);
  h.push_back((uint8_t)(frameCount >> 8)); h.push_back((uint8_t)(frameCount));
  for (int i = 0; i < 15; ++i) h.push_back(0);
  return h;  // 40 bytes
}

static Bytes uploadAddress(const std::vector<uint16_t>& lengths) {
  Bytes a{0xEA, 0x02};
  uint32_t offset = 0;
  for (uint16_t len : lengths) {
    a.push_back((uint8_t)(offset >> 24)); a.push_back((uint8_t)(offset >> 16));
    a.push_back((uint8_t)(offset >> 8));  a.push_back((uint8_t)(offset));
    a.push_back((uint8_t)(len >> 8));     a.push_back((uint8_t)(len));
    offset += len;
  }
  return a;
}

bool buildUpload(const std::vector<std::vector<RGB>>& frames,
                 std::vector<UploadStep>& steps) {
  int n = (int)frames.size();
  if (n < 1 || n > MAX_UPLOAD_FRAMES) return false;

  std::vector<Bytes> blocks;
  std::vector<uint16_t> lengths;
  blocks.reserve(n);
  lengths.reserve(n);
  uint8_t blob[BYTES_PER_FRAME];
  uint8_t comp[700];  // >= lz4MaxOutput(512)
  for (const auto& f : frames) {
    if ((int)f.size() != PIXELS) return false;
    frameBlob(f.data(), blob);
    size_t clen = lz4CompressBlock(blob, BYTES_PER_FRAME, comp, sizeof(comp));
    if (clen == 0 || clen > 0xFFFF) return false;
    blocks.emplace_back(comp, comp + clen);
    lengths.push_back((uint16_t)clen);
  }

  steps.clear();
  steps.push_back({uploadHeader(n), true, "header"});
  steps.push_back({uploadAddress(lengths), true, "address"});
  for (int i = 0; i < n; ++i) {
    Bytes p{0xEA, 0x03, (uint8_t)((i + 1) >> 8), (uint8_t)((i + 1))};
    p.insert(p.end(), blocks[i].begin(), blocks[i].end());
    steps.push_back({std::move(p), true, "content"});
  }
  steps.push_back({Bytes{0xEA, 0x04, 0x00}, true, "end"});
  return true;
}

// --- state / replies -------------------------------------------------------
// Return a pointer to the EA 81 body in a bare or magichome-wrapped packet.
static const uint8_t* stateBody(const uint8_t* p, size_t len, size_t& bodyLen) {
  if (len >= 2 && p[0] == 0xEA && p[1] == 0x81) { bodyLen = len; return p; }
  if (len >= 10 && p[2] == 0x80 && p[3] == 0x00 && p[8] == 0xEA && p[9] == 0x81) {
    bodyLen = len - 8; return p + 8;
  }
  return nullptr;
}

State parseState(const uint8_t* packet, size_t len) {
  State s;
  size_t bl;
  const uint8_t* body = stateBody(packet, len, bl);
  if (!body || bl < 10) return s;
  s.valid = true;
  s.product = (uint16_t)((body[3] << 8) | body[4]);
  s.firmware = body[5];
  s.power = (body[6] == 0x23) ? 1 : (body[6] == 0x24) ? 0 : -1;
  s.mode = body[7];
  return s;
}

int parseUploadReply(const uint8_t* packet, size_t len, uint8_t& status, uint16_t& index) {
  const uint8_t* body = packet;
  size_t blen = len;
  if (len >= 8 && packet[2] == 0x80 && packet[3] == 0x00) {
    int plen = (int)packet[6] - 1;
    if (plen < 0) return 0;
    body = packet + 8;
    blen = (size_t)plen;
  }
  if (blen < 3 || body[0] != 0xEA) return 0;
  int step = body[1];
  if (step < 1 || step > 4) return 0;
  index = 0;
  if (step == 3) {
    if (blen < 5) return 0;
    index = (uint16_t)((body[2] << 8) | body[3]);
    status = body[4];
  } else {
    status = body[2];
  }
  return step;
}

}  // namespace proto
