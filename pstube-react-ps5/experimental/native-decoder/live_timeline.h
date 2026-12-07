#pragma once
#include <stdint.h>
namespace pstube_native {
constexpr int64_t LivePtsUnset=INT64_MIN;
constexpr int64_t LivePtsPeriod=95443717689LL; // MPEG-TS 33-bit / 90 kHz, microseconds.
inline int64_t liveFrameStepUs(int numerator,int denominator,unsigned advertised){
    if(denominator>0 && numerator>=denominator && numerator<=60LL*denominator)
        return (1000000LL*denominator+numerator/2)/numerator;
    return advertised && advertised<=60?(1000000LL+advertised/2)/advertised:33367;
}
inline int64_t liveWrappedPts(int64_t value){value%=LivePtsPeriod;return value<0?value+LivePtsPeriod:value;}
inline int64_t liveUnwrapPts(int64_t value,int64_t anchor){int64_t delta=liveWrappedPts(value)-liveWrappedPts(anchor);if(delta>LivePtsPeriod/2)delta-=LivePtsPeriod;if(delta<-LivePtsPeriod/2)delta+=LivePtsPeriod;return anchor+delta;}
inline unsigned liveAudioTrim(int64_t stamp,int64_t anchor,unsigned samples){if(stamp>=anchor)return 0;uint64_t gap=uint64_t(anchor-stamp);if(gap>1000000)return samples;uint64_t trim=(gap*48000+999999)/1000000;return trim>samples?samples:unsigned(trim);}
}
