#pragma once
#include <stdint.h>
namespace pstube_native {
inline uint64_t cadenceGapThreshold(unsigned fps){if(!fps || fps>60)fps=60;return (1500000ull+fps-1)/fps;}
class FramePacing {
    uint64_t origin=0,number=0;unsigned numerator=60,denominator=1;bool active=false;
public:
    void configure(unsigned nominal,bool fractional){numerator=nominal && nominal<=60?nominal:60;denominator=1;if(fractional && (numerator==24 || numerator==30 || numerator==60)){numerator*=1000;denominator=1001;}reset();}
    double framesPerSecond()const{return double(numerator)/denominator;}
    void reset(){origin=number=0;active=false;}
    // Absolute deadlines avoid rounding drift and preserve late-frame debt.
    uint64_t deadline(uint64_t now) {
        if(!active){origin=now;active=true;}
        return origin+(number++*1000000ull*denominator)/numerator;
    }
};
// Public PS5 native runtime queries status into 16 uint64_t words. Its
// current firmware writes beyond the older 64-byte prefix. Keep the complete
// 128-byte storage plus sentinels; only word3 (flip marker) is interpreted.
struct alignas(16) NativeFlipStatus {
    uint64_t words[16]{};
    uint64_t guard[2]={0x5053545542454653ull,0xfeedface12345678ull};
    bool intact() const {return guard[0]==0x5053545542454653ull && guard[1]==0xfeedface12345678ull;}
    int64_t marker() const {return static_cast<int64_t>(words[3]);}
};
static_assert(__builtin_offsetof(NativeFlipStatus,guard)==128);
}
