// Command builders and state parser for the Surplife IOTBT curtain (0x00C2).
// Ported from ha-surplife-ble core/curtain_c2.py, native_text.py, painting.py.
#pragma once
#include <stdint.h>
#include <vector>
#include "framing.h"

namespace proto {

static const int GRID = 16;
static const int PIXELS = GRID * GRID;        // 256
static const int BYTES_PER_FRAME = PIXELS * 2;  // 512
static const int MAX_UPLOAD_FRAMES = 128;
static const uint16_t PRODUCT_C2 = 0x00C2;

struct RGB { uint8_t r, g, b; };

// A payload plus the command family byte for the transport header.
struct Command { Bytes payload; uint8_t cmdId; };

// One step of an animation upload. `acked` steps must get an EA reply before
// the next step is sent (the device's flow control).
struct UploadStep { Bytes payload; bool acked; const char* name; };

// Decoded EA 81 state. Color/brightness are never reported by the device.
struct State {
  bool valid = false;
  uint16_t product = 0;
  uint8_t firmware = 0;
  int power = -1;   // 1 on, 0 off, -1 unknown
  uint8_t mode = 0;
};

// ---- color / pixel packing ------------------------------------------------
// 16-bit stored pixel: (H<<9)|(S<<5)|V. Used by animation upload frames.
uint16_t pixelHsv16(uint8_t r, uint8_t g, uint8_t b);
// 16-bit color word (hue_deg<<7)|sat_percent. Used by native text & painting.
// Preserves the two hardware-verified presets: red 0x0064, green 0x3be4.
uint16_t colorWord(uint8_t r, uint8_t g, uint8_t b);

// ---- basic commands -------------------------------------------------------
Command stateQuery();
Command power(bool on);
Command colorRgb(uint8_t r, uint8_t g, uint8_t b, uint8_t brightness /*0-100*/);
Command effect(uint8_t id, uint8_t speed, uint8_t brightness);
Command play(uint8_t mode, uint8_t speed, uint8_t brightness);

// ---- native scrolling text (E2 04 bitmap + E2 05 playback) ----------------
// `message` is ASCII (<=30 chars). Returns false on an unsupported character.
bool buildTextBitmap(const char* message, RGB color, Command& out);
// animation: 0 fixed,1 twinkle,2 left,3 right,4 up,5 down.
Command buildTextPlayback(uint8_t speed, uint8_t brightness, uint8_t animation);

// ---- animation upload (images / GIFs) -------------------------------------
// Map row-major image pixels (index y*16+x) to the device buffer order
// (index column*16+row), controller on the left.
void imageToBufferOrder(const RGB* rowMajor, RGB* bufferOut);
// Pack 256 buffer-order pixels into a 512-byte big-endian HSV16 blob.
void frameBlob(const RGB* bufferPixels, uint8_t out[BYTES_PER_FRAME]);
// Build EA 01..EA 04 steps for `frames` (each 256 buffer-order pixels).
// Returns false if frameCount is out of range or compression failed.
bool buildUpload(const std::vector<std::vector<RGB>>& bufferFrames,
                 std::vector<UploadStep>& stepsOut);

// ---- state ----------------------------------------------------------------
State parseState(const uint8_t* packet, size_t len);
// Decode an EA 01..04 upload reply. Returns the step (1-4) or 0 if not a reply;
// sets `status` (0 = ok) and `index` (content-frame index, else 0).
int parseUploadReply(const uint8_t* packet, size_t len, uint8_t& status, uint16_t& index);

}  // namespace proto
