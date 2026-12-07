#pragma once

namespace smarttube {
// The live decoder handles an even 4:2:0 frame within the UHD pixel budget
// in either orientation. Display buffers keep their landscape dimensions.
constexpr bool fitsUhd420(unsigned width, unsigned height) {
    return width >= 2 && height >= 2 && ((width | height) & 1u) == 0 &&
           width <= 3840 && height <= 3840 && (width <= 2160 || height <= 2160);
}
}
