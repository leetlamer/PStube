#pragma once
#include "../../src/shared/video_dimensions.h"
#include <stdint.h>
#include <stddef.h>
#include <algorithm>
#include <string.h>
namespace pstube_native {
struct PreviewRect {unsigned x,y,w,h;};
inline PreviewRect previewRect(unsigned w,unsigned h,unsigned ow,unsigned oh){unsigned dw=ow,dh=oh;if(uint64_t(w)*oh>uint64_t(h)*ow)dh=std::max(1u,unsigned(uint64_t(h)*ow/w));else dw=std::max(1u,unsigned(uint64_t(w)*oh/h));return {(ow-dw)/2,(oh-dh)/2,dw,dh};}
inline uint8_t clampPreview(int v) {return static_cast<uint8_t>(v<0?0:v>255?255:v);}
// BT.709 limited-range SDR. Nearest-neighbour preview, not the final scaler.
inline uint32_t previewRgb(unsigned y,unsigned u,unsigned v) {
    int c=static_cast<int>(y)-16,d=static_cast<int>(u)-128,e=static_cast<int>(v)-128;
    unsigned r=clampPreview((298*c+459*e+128)>>8);
    unsigned g=clampPreview((298*c-55*d-136*e+128)>>8);
    unsigned b=clampPreview((298*c+541*d+128)>>8);
    return 0xff000000u|(b<<16)|(g<<8)|r;
}
inline bool previewNv12(const uint8_t* source,size_t bytes,unsigned width,unsigned height,unsigned pitch,
                        uint32_t* output,size_t words,unsigned outWidth,unsigned outHeight,unsigned beginRow=0,unsigned endRow=0) {
    if(!source || !output || !width || !height || (width&1) || (height&1) || pitch<width ||
       !outWidth || !outHeight || outWidth>3840 || outHeight>2160 || !smarttube::fitsUhd420(width,height) || pitch>8192 ||
       uint64_t(pitch)*height*3/2>bytes || uint64_t(outWidth)*outHeight>words) return false;
    if(!endRow)endRow=outHeight;if(beginRow>endRow || endRow>outHeight)return false;
    if(width==outWidth && height==outHeight){
        const uint8_t* uv=source+size_t(pitch)*height;
        for(unsigned y=beginRow;y<endRow;++y){const uint8_t* luma=source+size_t(y)*pitch;const uint8_t* chroma=uv+size_t(y/2)*pitch;uint32_t* row=output+size_t(y)*outWidth;
            for(unsigned x=0;x<width;x+=2){unsigned u=chroma[x],v=chroma[x+1];row[x]=previewRgb(luma[x],u,v);row[x+1]=previewRgb(luma[x+1],u,v);}}
        return true;
    }
    // Exact nearest-neighbour 3:2 expansion for 1440p SDR on a UHD display.
    // Only reuse a row written by this worker, even at an odd split.
    if(width==2560 && height==1440 && outWidth==3840 && outHeight==2160){
        const uint8_t* uv=source+size_t(pitch)*height;
        for(unsigned y=beginRow;y<endRow;++y){
            uint32_t* row=output+size_t(y)*outWidth;
            if(y>beginRow && y%3==1){
                memcpy(row,row-outWidth,outWidth*sizeof(*row));
                continue;
            }
            const unsigned sy=y*2/3;
            const uint8_t* luma=source+size_t(sy)*pitch;
            const uint8_t* chroma=uv+size_t(sy/2)*pitch;
            for(unsigned x=0;x<width;x+=2){
                const unsigned u=chroma[x],v=chroma[x+1];
                row[0]=row[1]=previewRgb(luma[x],u,v);
                row[2]=previewRgb(luma[x+1],u,v);
                row+=3;
            }
        }
        return true;
    }
    const auto fit=previewRect(width,height,outWidth,outHeight);
    unsigned sourceX[3840];for(unsigned x=0;x<fit.w;++x)sourceX[x]=uint64_t(x)*width/fit.w;
    const uint8_t* uv=source+size_t(pitch)*height;
    if(fit.w>=width && fit.h>=height){unsigned lastSy=UINT32_MAX;for(unsigned y=beginRow;y<endRow;++y){uint32_t* row=output+size_t(y)*outWidth;if(y<fit.y || y>=fit.y+fit.h){std::fill(row,row+outWidth,0xff000000u);continue;}unsigned sy=uint64_t(y-fit.y)*height/fit.h;if(y>beginRow && sy==lastSy){memcpy(row,row-outWidth,size_t(outWidth)*4);continue;}lastSy=sy;std::fill(row,row+fit.x,0xff000000u);std::fill(row+fit.x+fit.w,row+outWidth,0xff000000u);const uint8_t* luma=source+size_t(sy)*pitch;const uint8_t* chroma=uv+size_t(sy/2)*pitch;unsigned previous=UINT32_MAX;uint32_t color=0;for(unsigned x=0;x<fit.w;++x){unsigned sx=sourceX[x];if(sx!=previous){color=previewRgb(luma[sx],chroma[sx&~1u],chroma[(sx&~1u)+1]);previous=sx;}row[fit.x+x]=color;}}return true;}
    for(unsigned y=beginRow;y<endRow;++y) {
        if(y<fit.y || y>=fit.y+fit.h){std::fill(output+size_t(y)*outWidth,output+size_t(y+1)*outWidth,0xff000000u);continue;}
        unsigned sy=uint64_t(y-fit.y)*height/fit.h;
        const uint8_t* luma=source+size_t(sy)*pitch;
        const uint8_t* chroma=uv+size_t(sy/2)*pitch;
        for(unsigned x=0;x<outWidth;++x) {
            if(x<fit.x || x>=fit.x+fit.w){output[size_t(y)*outWidth+x]=0xff000000u;continue;}
            unsigned sx=sourceX[x-fit.x];
            output[size_t(y)*outWidth+x]=previewRgb(luma[sx],chroma[sx&~1u],chroma[(sx&~1u)+1]);
        }
    }
    return true;
}
}

namespace pstube_native {
struct PreviewAxis {unsigned first=0,next=0,weight=0;};
inline PreviewAxis previewAxis(unsigned destination,unsigned sourceSize,unsigned destinationSize){
    int64_t fixed=(int64_t(2)*destination+1)*sourceSize*256/(int64_t(2)*destinationSize)-128;
    if(fixed<0)fixed=0;int64_t last=int64_t(sourceSize-1)*256;if(fixed>last)fixed=last;
    unsigned first=static_cast<unsigned>(fixed>>8);return {first,first+1<sourceSize?first+1:first,static_cast<unsigned>(fixed&255)};
}
inline unsigned previewMix(unsigned a,unsigned b,unsigned c,unsigned d,unsigned wx,unsigned wy){
    unsigned top=a*(256-wx)+b*wx,bottom=c*(256-wx)+d*wx;
    return (top*(256-wy)+bottom*wy+32768)>>16;
}
// Centre-aligned bilinear luma/chroma filtering; retains BT.709 limited conversion.
inline bool previewNv12Filtered(const uint8_t* source,size_t bytes,unsigned width,unsigned height,unsigned pitch,
                               uint32_t* output,size_t words,unsigned outWidth,unsigned outHeight,unsigned beginRow=0,unsigned endRow=0){
    if(!source || !output || !width || !height || (width&1) || (height&1) || pitch<width || !smarttube::fitsUhd420(width,height) || pitch>8192 ||
       !outWidth || !outHeight || outWidth>3840 || outHeight>2160 || uint64_t(pitch)*height*3/2>bytes || uint64_t(outWidth)*outHeight>words)return false;
    if(!endRow)endRow=outHeight;if(beginRow>endRow || endRow>outHeight)return false;
    const auto geometry=previewRect(width,height,outWidth,outHeight);PreviewAxis lx[3840],cx[3840];for(unsigned x=0;x<geometry.w;++x){lx[x]=previewAxis(x,width,geometry.w);cx[x]=previewAxis(x,width/2,geometry.w);}
    const auto fit=previewRect(width,height,outWidth,outHeight);
    const uint8_t* uv=source+size_t(pitch)*height;
    for(unsigned y=beginRow;y<endRow;++y){if(y<fit.y || y>=fit.y+fit.h){std::fill(output+size_t(y)*outWidth,output+size_t(y+1)*outWidth,0xff000000u);continue;}auto ly=previewAxis(y-fit.y,height,fit.h),cy=previewAxis(y-fit.y,height/2,fit.h);
        const uint8_t* y0=source+size_t(ly.first)*pitch;const uint8_t* y1=source+size_t(ly.next)*pitch;
        const uint8_t* c0=uv+size_t(cy.first)*pitch;const uint8_t* c1=uv+size_t(cy.next)*pitch;
        for(unsigned x=0;x<outWidth;++x){if(x<fit.x || x>=fit.x+fit.w){output[size_t(y)*outWidth+x]=0xff000000u;continue;}const auto& l=lx[x-fit.x];const auto& c=cx[x-fit.x];unsigned a=c.first*2,b=c.next*2;
            unsigned yy=previewMix(y0[l.first],y0[l.next],y1[l.first],y1[l.next],l.weight,ly.weight);
            unsigned u=previewMix(c0[a],c0[b],c1[a],c1[b],c.weight,cy.weight);
            unsigned v=previewMix(c0[a+1],c0[b+1],c1[a+1],c1[b+1],c.weight,cy.weight);
            output[size_t(y)*outWidth+x]=previewRgb(yy,u,v);
        }
    }return true;
}
}
