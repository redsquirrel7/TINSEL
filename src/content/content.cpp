#include "content.h"
#include "assets.h"
#include <string.h>

namespace content {

static std::vector<Slot> gSlots;
static int gActive = 0;

static void copyStr(char* dst, size_t cap, const char* src) {
  strncpy(dst, src ? src : "", cap - 1);
  dst[cap - 1] = '\0';
}

void init() {
  gSlots.clear();
  for (int i = 0; i < DEFAULT_TEXT_COUNT; ++i) {
    const DefaultText& d = DEFAULT_TEXTS[i];
    Slot s{};
    s.kind = TEXT;
    copyStr(s.name, sizeof(s.name), d.name);
    copyStr(s.text, sizeof(s.text), d.text);
    s.color = d.color;
    s.animation = d.animation;
    s.speed = d.speed;
    s.brightness = d.brightness;
    s.asset = nullptr;
    gSlots.push_back(s);
  }
  for (int i = 0; i < IMAGE_ASSET_COUNT; ++i) {
    const ImageAsset& a = IMAGE_ASSETS[i];
    Slot s{};
    s.kind = IMAGE;
    copyStr(s.name, sizeof(s.name), a.name);
    s.speed = a.speed;
    s.brightness = a.brightness;
    s.asset = &a;
    gSlots.push_back(s);
  }
  if (gSlots.empty()) {
    // Never leave the device with nothing to cast.
    Slot s{};
    s.kind = TEXT;
    copyStr(s.name, sizeof(s.name), "Hello");
    copyStr(s.text, sizeof(s.text), "HELLO");
    s.color = RGB{0, 255, 0};
    s.animation = 2; s.speed = 50; s.brightness = 80;
    gSlots.push_back(s);
  }
  gActive = 0;
}

int count() { return (int)gSlots.size(); }
Slot& at(int i) { return gSlots[i]; }
int active() { return gActive; }
void setActive(int i) { if (i >= 0 && i < count()) gActive = i; }
void cycle() { if (count()) gActive = (gActive + 1) % count(); }

void imageFrames(const Slot& s, std::vector<std::vector<RGB>>& out) {
  out.clear();
  if (s.kind != IMAGE || !s.asset) return;
  const ImageAsset& a = *s.asset;
  out.reserve(a.frameCount);
  for (int f = 0; f < a.frameCount; ++f) {
    const RGB* rowMajor = a.frames + (size_t)f * proto::PIXELS;
    std::vector<RGB> buf(proto::PIXELS);
    proto::imageToBufferOrder(rowMajor, buf.data());
    out.push_back(std::move(buf));
  }
}

}  // namespace content
