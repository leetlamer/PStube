#pragma once
#include <stdint.h>
#include <stddef.h>
namespace pstube_native {
// Fixed movement per presented source picture; no wall-clock animation that
// could conceal dropped/repeated presentation. Draw only into the linear copy.
inline bool drawMotionReference(uint32_t* pixels,size_t capacity,unsigned width,unsigned height,uint64_t frame,bool plain){
    if(!pixels || width<320 || height<128 || width>8192 || height>8192 || capacity<size_t(width)*height)return false;
    if(plain)for(size_t i=0;i<size_t(width)*height;++i)pixels[i]=0xff101010;
    unsigned top=height/3,bottom=top+height/8,margin=width/16,span=width-2*margin,bar=width/80;
    unsigned steps=span/8,position=margin+static_cast<unsigned>(frame%steps)*8;
    for(unsigned y=top;y<bottom;++y)for(unsigned x=margin;x<width-margin;++x){
        uint32_t color=0xff202020;if((x-margin)%128<2)color=0xff606060;
        if(x>=position && x-position<bar)color=0xff00ffff;
        pixels[size_t(y)*width+x]=color;
    }
    // Eight bit frame counter makes repeated/skipped picture progression visible.
    for(unsigned bit=0;bit<8;++bit)for(unsigned y=bottom+8;y<bottom+24;++y)for(unsigned x=margin+bit*24;x<margin+bit*24+16;++x)
        pixels[size_t(y)*width+x]=(frame&(uint64_t(1)<<bit))?0xffffffff:0xff303030;
    return true;
}
}
