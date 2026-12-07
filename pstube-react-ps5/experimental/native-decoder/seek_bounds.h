#pragma once
#include <algorithm>
#include <cstdint>
namespace pstube_native {
// Reserve a short playable tail; preceding-keyframe preroll handles random access.
inline int64_t seekStep(int64_t duration){return duration>0 && duration<60000000?5000000:30000000;}
inline int64_t boundedSeek(int64_t requested,int64_t duration){
    return duration>0?std::min(std::max<int64_t>(0,requested),std::max<int64_t>(0,duration-500000)):std::max<int64_t>(0,requested);
}
inline unsigned boundedPlaybackFrames(unsigned seconds,int64_t firstPts,int64_t duration,unsigned fps){
    if(!fps || fps>60)return 0;
    unsigned maximum=seconds*fps;
    if(duration<=0)return maximum;
    int64_t remaining=duration>firstPts?(duration-firstPts):0;
    // Use quotient/remainder to avoid overflowing a long duration * fps.
    int64_t frames=remaining/1000000*fps+remaining%1000000*fps/1000000-2;
    return frames>0?static_cast<unsigned>(std::min<int64_t>(maximum,frames)):0;
}
}
