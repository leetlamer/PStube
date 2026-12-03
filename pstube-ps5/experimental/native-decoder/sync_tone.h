#pragma once
#include <stdint.h>
namespace pstube_native {
inline int16_t syncToneSample(uint64_t sample) {
    if(sample>=96000 || sample%48000>=3840) return 0;
    return (sample%96)<48?1500:-1500; // 500Hz, modest level, 80ms per second.
}
inline bool syncFlashFrame(uint64_t frame) {return frame<120 && frame%60<5;}
}
