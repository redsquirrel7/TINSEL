// Minimal raw LZ4 block compressor (no frame header, no size prefix).
// The IOTBT curtain takes every animation frame as a raw LZ4 block. This is a
// standalone encoder producing valid LZ4 blocks the device firmware decodes.
// Format: https://github.com/lz4/lz4/blob/dev/doc/lz4_Block_format.md
#pragma once
#include <stdint.h>
#include <stddef.h>

namespace proto {

// Worst-case output size for `srcLen` input bytes.
inline size_t lz4MaxOutput(size_t srcLen) { return srcLen + (srcLen / 255) + 16; }

// Compress `src` into `dst` (capacity `dstCap`). Returns the compressed length,
// or 0 if the output did not fit. `dstCap` should be >= lz4MaxOutput(srcLen).
size_t lz4CompressBlock(const uint8_t* src, size_t srcLen,
                        uint8_t* dst, size_t dstCap);

}  // namespace proto
