// Native-text glyphs for the curtain. Captured 6-column masks where available,
// a generated 5x7 font otherwise. Ported from native_text.py.
#pragma once
#include <stdint.h>

namespace proto {

// Fill out[12] with a glyph for `c` (A-Z, 0-9, space, ! ? . - :). Lowercase is
// upper-cased. Returns false for an unsupported character. Each glyph is 6
// big-endian 16-bit columns (MSB = top row).
bool glyph12(char c, uint8_t out[12]);

}  // namespace proto
