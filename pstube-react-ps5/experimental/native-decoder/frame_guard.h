#pragma once
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace pstube_native {
// Caller has already checked the full pitched span against the returned slot.
// Ignore padding. Inspect both bytes of each P010 sample.
inline bool untouchedPlanes(const uint8_t* data,size_t rowBytes,size_t pitchBytes,size_t rows) {
    constexpr uint64_t marker=UINT64_C(0xa5a5a5a5a5a5a5a5);
    for(size_t y=0;y<rows;++y) {
        const uint8_t* row=data+y*pitchBytes;
        size_t x=0;
        for(;x+32<=rowBytes;x+=32) {
            uint64_t words[4];
            std::memcpy(words,row+x,sizeof(words));
            if(((words[0]^marker)|(words[1]^marker)|(words[2]^marker)|(words[3]^marker))!=0)return false;
        }
        for(;x<rowBytes;++x)if(row[x]!=0xa5)return false;
    }
    return true;
}

// Only repack the separate CPU presentation queue. The hardware decoder owns
// its own pool, with the original depth, alignment and lifetime.
inline bool fitsFifthPicture(size_t allocation,size_t alignedFrame) {
    return alignedFrame && !(alignedFrame%0x4000) && alignedFrame<=allocation/5;
}
}
