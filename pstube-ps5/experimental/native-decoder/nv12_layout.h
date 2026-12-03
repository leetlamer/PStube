#pragma once
#include <cstdint>
#include <cstddef>
#include <cstring>
namespace pstube_native {
// Preserve the verified packed NV12 plane offset. For unusual visible heights,
// clamp only complete edge rows left at the decoder's unwritten-output marker.
inline bool packNativeNv12(const uint8_t* source,size_t sourceBytes,unsigned width,unsigned height,unsigned pitch,uint8_t* destination,size_t capacity,unsigned* repaired=nullptr){
    if(repaired)*repaired=0;
    if(!source || !destination || !width || !height || (width&1) || (height&1) || width>3840 || height>2160 || pitch<width || pitch>8192)return false;
    size_t luma=size_t(pitch)*height,chroma=luma/2;if(luma+chroma>capacity || luma+chroma>sourceBytes)return false;
    memcpy(destination,source,luma+chroma);if(!(height&7))return true;
    auto edge=[&](uint8_t* plane,unsigned rows,unsigned limit){unsigned tail=0;while(tail<limit && tail+1<rows){const auto* row=plane+size_t(rows-1-tail)*pitch;bool untouched=true;for(unsigned x=0;x<width;++x)if(row[x]!=0xa5){untouched=false;break;}if(!untouched)break;++tail;}
        if(tail){const auto* row=plane+size_t(rows-tail-1)*pitch;for(unsigned i=rows-tail;i<rows;++i)memcpy(plane+size_t(i)*pitch,row,width);if(repaired)*repaired+=tail;}};
    edge(destination,height,8);edge(destination+luma,height/2,4);return true;
}
}
