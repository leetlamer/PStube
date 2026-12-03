#include "motion_reference.h"
#include <vector>
#include <assert.h>
#include <stdio.h>
using namespace pstube_native;
int main(){
    constexpr unsigned w=640,h=360;std::vector<uint32_t> p(size_t(w)*h+2,0x12345678);
    for(uint64_t f=0;f<900;++f){assert(drawMotionReference(p.data()+1,p.size()-2,w,h,f,true));assert(p.front()==0x12345678 && p.back()==0x12345678);
        unsigned x=w/16+unsigned(f/1%((w-2*(w/16))/8))*8;assert(p[1+size_t(h/3)*w+x]==0xff00ffff);
    }
    std::vector<uint32_t> full(size_t(1920)*1080+2,0x12345678);
    assert(drawMotionReference(full.data()+1,full.size()-2,1920,1080,209,true));assert(full.front()==0x12345678 && full.back()==0x12345678);
    auto first=p[1];assert(drawMotionReference(p.data()+1,p.size()-2,w,h,1,false) && p[1]==first);
    assert(!drawMotionReference(p.data()+1,1,w,h,0,false));assert(!drawMotionReference(nullptr,0,w,h,0,true));assert(!drawMotionReference(p.data()+1,p.size()-2,319,128,0,true));
    puts("PASS: deterministic per-frame motion, 900 frames, bounds guards and overlay preservation");
}
