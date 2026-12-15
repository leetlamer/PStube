#pragma once
#include <cstdint>

namespace smarttube {
// The live decoder handles an even 4:2:0 frame within the UHD pixel budget
// in either orientation. Display buffers keep their landscape dimensions.
constexpr bool fitsUhd420(unsigned width, unsigned height) {
    return width >= 2 && height >= 2 && ((width | height) & 1u) == 0 &&
           width <= 3840 && height <= 3840 && (width <= 2160 || height <= 2160);
}

constexpr int64_t liveDecoderPixelLimit(unsigned width, unsigned height) {
    if (!fitsUhd420(width, height)) return 0;
    // FFmpeg validates a stride-aligned width, even when the visible frame is narrower.
    const int64_t alignedWidth = (width + 63u) & ~63u;
    const int64_t alignedHeight = (height + 31u) & ~31u;
    const int64_t padded = int64_t(width + 32u) * (height + 32u);
    return padded > alignedWidth * alignedHeight ? padded : alignedWidth * alignedHeight;
}
}
