#pragma once
#include "../../src/tile.h"
#include <algorithm>
#include "native_hdr10.h"
#include <string.h>
namespace pstube_native {
struct NativeOutputSize {unsigned width=1920,height=1080;};
inline NativeOutputSize nativeOutputSize(unsigned sourceHeight,unsigned displayWidth,unsigned displayHeight,unsigned sourceWidth=0){
    if((sourceHeight>1440 || sourceWidth>2560) && displayWidth>=3840 && displayHeight>=2160)return {3840,2160};
    if((sourceHeight>1080 || sourceWidth>1920) && displayWidth>=2560 && displayHeight>=1440)return {2560,1440};
    return {};
}
inline void nativeOutputSample(const uint32_t* source,unsigned width,unsigned height,uint32_t* ui){
    if(width==3840 && height==2160){
        for(unsigned y=0;y<1080;++y){
            const auto* row=source+size_t(2*y)*width;
            for(unsigned x=0;x<1920;++x)ui[size_t(y)*1920+x]=row[2*x];
        }
        return;
    }
    unsigned sampleX[1920];for(unsigned x=0;x<1920;++x)sampleX[x]=uint64_t(x)*width/1920;
    for(unsigned y=0;y<1080;++y){const uint32_t* row=source+size_t(uint64_t(y)*height/1080)*width;for(unsigned x=0;x<1920;++x)ui[size_t(y)*1920+x]=row[sampleX[x]];}
}
inline void nativeOutputExpandUi(const uint32_t* ui,unsigned width,unsigned height,uint32_t* output){
    unsigned sampleX[3840];for(unsigned x=0;x<width;++x)sampleX[x]=uint64_t(x)*1920/width;
    for(unsigned y=0;y<height;++y){const uint32_t* row=ui+size_t(uint64_t(y)*1080/height)*1920;for(unsigned x=0;x<width;++x)output[size_t(y)*width+x]=row[sampleX[x]];}
}
// Only these two bands are opaque in the standard transport. Their previous
// 1080p rows fit in the otherwise unused middle of the transport bitmap cache.
inline unsigned nativeOpaqueRegion(const uint32_t* ui,uint32_t* previous,uint32_t* tiled,bool hdr,bool valid,
                                   unsigned left,unsigned top,unsigned width,unsigned height){
    unsigned updated=0;
    for(unsigned line=0;line<height;++line){
        unsigned y=top+line;
        const uint32_t* row=ui+size_t(y)*1920+left;
        uint32_t* cached=previous+size_t(line)*width;
        if(valid && !memcmp(cached,row,width*sizeof(*row)))continue;
        unsigned dy=2*y;
        size_t base=size_t(dy/128)*128*3840;
        unsigned a=TileOffsets.y[dy%128],b=TileOffsets.y[(dy+1)%128];
        uint32_t previousColor=row[0],color=hdr?hdrUiPixel(row[0]):row[0];
        for(unsigned x=0;x<width;x+=2){
            uint32_t pair[4];
            for(unsigned lane=0;lane<2;++lane){
                uint32_t next=row[x+lane];
                if(next!=previousColor){previousColor=next;color=hdr?hdrUiPixel(next):next;}
                pair[2*lane]=pair[2*lane+1]=color;
            }
            unsigned dx=2*(left+x);size_t tile=base+size_t(dx/512)*65536;
            unsigned offset=TileOffsets.x[(dx%512)/4];
            memcpy(tiled+tile+(offset^a),pair,sizeof(pair));
            memcpy(tiled+tile+(offset^b),pair,sizeof(pair));
        }
        memcpy(cached,row,width*sizeof(*row));++updated;
    }
    return updated;
}
inline unsigned nativeTransportBands(const uint32_t* ui,uint32_t* cache,uint32_t* tiled,bool hdr,bool valid){
    unsigned rows=nativeOpaqueRegion(ui,cache,tiled,hdr,valid,0,0,1920,118);
    return rows+nativeOpaqueRegion(ui,cache+1920*118,tiled,hdr,valid,0,780,1920,300);
}
// Patch only UI pixels; untouched native-resolution video pixels keep their detail.
// Scanout starts from the clean full-resolution frame on every refresh, so closing
// controls/seek panels cannot leave their pixels in the video background.
inline void nativeOutputOverlay(const uint32_t* source,unsigned width,unsigned height,const uint32_t* ui,uint32_t* tiled,bool hdr=false){
    // Exact 2x UI scale: adjacent pairs are contiguous in the verified tile map.
    // Precompute X once and use two 64-bit writes per changed UI pixel.
    if(width==3840 && height==2160){size_t xoffset[1920];for(unsigned x=0;x<1920;++x){unsigned dx=x*2;xoffset[x]=size_t(dx/512)*65536+PS5_TileOffset(dx%512,0);}
        for(unsigned y=0;y<1080;++y){unsigned dy=y*2;size_t base=size_t(dy/128)*128*width;uint32_t a=PS5_TileOffset(0,dy%128),b=PS5_TileOffset(0,(dy+1)%128);const uint32_t* row=ui+size_t(y)*1920;const uint32_t* clean=source+size_t(dy)*width;
            for(unsigned x=0;x<1920;++x){uint32_t pixel=row[x];if(pixel==clean[x*2])continue;if(hdr)pixel=hdrUiPixel(pixel);uint64_t pair=uint64_t(pixel)|(uint64_t(pixel)<<32);size_t tile=xoffset[x]&~size_t(65535),within=xoffset[x]&65535;memcpy(tiled+base+tile+(within^a),&pair,8);memcpy(tiled+base+tile+(within^b),&pair,8);}}
        return;}
    for(unsigned y=0;y<1080;++y){unsigned sy=uint64_t(y)*height/1080;for(unsigned x=0;x<1920;++x){unsigned sx=uint64_t(x)*width/1920;uint32_t pixel=ui[size_t(y)*1920+x];if(pixel==source[size_t(sy)*width+sx])continue;
        if(hdr)pixel=hdrUiPixel(pixel);
        unsigned x0=(uint64_t(x)*width+1919)/1920,x1=(uint64_t(x+1)*width+1919)/1920;
        unsigned y0=(uint64_t(y)*height+1079)/1080,y1=(uint64_t(y+1)*height+1079)/1080;
        for(unsigned dy=y0;dy<y1;++dy)for(unsigned dx=x0;dx<x1;++dx)tiled[PS5_TilePixel(dx,dy,width)]=pixel;
    }}
}
}
