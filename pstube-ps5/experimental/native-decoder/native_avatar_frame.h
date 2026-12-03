#pragma once
#include "../../src/shared/app_ui.h"
namespace pstube_native {
inline bool frameNativeAvatar(smarttube::Image& image,uint32_t* pixels,size_t capacity){
    if(!pixels || image.width!=192 || image.height!=192 || image.data()!=pixels || capacity<270*270)return false;
    // Expand backwards so the larger destination never overwrites an unread source.
    for(int y=269;y>=0;--y)for(int x=269;x>=0;--x)pixels[y*270+x]=(x>=39 && x<231 && y>=39 && y<231)?pixels[(y-39)*192+x-39]:0xff152331;
    image.width=image.height=270;image.externalCount=270*270;return true;
}
}
