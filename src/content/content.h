// Content slots cast to curtains. Text slots are built on the device (and are
// editable from the web UI); image/GIF slots reference frames baked into flash
// by tools/bake_assets.py (see assets.cpp / assets.h).
#pragma once
#include "../protocol/curtain.h"
#include <vector>

namespace content {

using proto::RGB;

// A baked image or animation: `frameCount` frames of 256 row-major RGB pixels,
// stored contiguously in flash (frame f pixel i = frames[f*256 + i]).
struct ImageAsset {
  const char* name;
  uint16_t frameCount;
  const RGB* frames;
  uint8_t speed;       // E2 09 play speed 0-100
  uint8_t brightness;  // 1-100
};

enum Kind { TEXT, IMAGE };

struct Slot {
  Kind kind;
  char name[20];
  // TEXT fields
  char text[31];
  RGB color;
  uint8_t animation;   // 0 fixed,1 twinkle,2 left,3 right,4 up,5 down
  uint8_t speed;       // 0-100
  uint8_t brightness;  // 1-100
  // IMAGE field
  const ImageAsset* asset;
};

void init();
int count();
Slot& at(int i);
int active();
void setActive(int i);
void cycle();

// Fill `out` with buffer-order frames ready for proto::buildUpload().
void imageFrames(const Slot& s, std::vector<std::vector<RGB>>& out);

}  // namespace content
