#pragma once
#include <algorithm>
#include <cstdint>

namespace smarttube {
struct PhotoTap {int first,second;unsigned fraction;};

// Map destination pixel centers onto the cropped source. Clamp both ends so
// a clipped card and a one-pixel source use the same sampling convention.
inline PhotoTap photoTap(int pixel,int targetSize,int sourceSize){
    const int pos=int((int64_t(2*pixel+1)*sourceSize*128)/targetSize)-128;
    const int fixed=std::clamp(pos,0,(sourceSize-1)*256);
    const int first=fixed/256;
    return {first,std::min(first+1,sourceSize-1),unsigned(fixed%256)};
}

inline uint32_t mixPhotoPixels(uint32_t a,uint32_t b,unsigned fraction){
    constexpr uint32_t rb=0x00ff00ff;
    const unsigned left=256-fraction;
    const auto redBlue=(((a&rb)*left+(b&rb)*fraction+0x00800080)>>8)&rb;
    const auto green=(((a>>8)&255)*left+((b>>8)&255)*fraction+128)&0xff00;
    return 0xff000000|redBlue|green;
}
}
