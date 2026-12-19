#include "../experimental/native-decoder/frame_guard.h"
#include <cassert>
#include <vector>
#include <cstdio>
using namespace pstube_native;
int main(){
    for(size_t width:{2,8,30,32,34,62,64,66,3840,7680}){
        const size_t pitch=width+18;
        std::vector<uint8_t> pixels(1+pitch*6,0xa5);
        auto data=pixels.data()+1;
        for(size_t y=0;y<6;++y)data[y*pitch+width]=0;
        assert(untouchedPlanes(data,width,pitch,6));
        for(size_t y=0;y<6;++y)for(size_t x:{size_t(0),width/2,width-1}){
            data[y*pitch+x]=0;
            assert(!untouchedPlanes(data,width,pitch,6));
            data[y*pitch+x]=0xa5;
        }
    }
    const size_t mem=64u<<20,frame=(12541952+16383)&~size_t(16383);
    assert(fitsFifthPicture(mem,frame));
    assert(!fitsFifthPicture(mem,0) && !fitsFifthPicture(mem,frame-1));
    assert(!fitsFifthPicture(mem,16u<<20) && !fitsFifthPicture(5*frame-1,frame));
    std::puts("PASS: NV12 and P010 unwritten guard, padding, unaligned data and bounded 4K queue");
}
