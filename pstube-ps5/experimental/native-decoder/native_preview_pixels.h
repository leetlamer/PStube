#pragma once
#include "../../src/shared/app_ui.h"
namespace pstube_native {
inline bool nativePreviewPixels(const smarttube::Image& sheet,smarttube::Rect crop,uint32_t* output,size_t capacity){
    if(!output || capacity<480*270 || sheet.width<1 || sheet.height<1 || sheet.pixelCount()<size_t(sheet.width)*sheet.height || crop.x<0 || crop.y<0 || crop.w<=0 || crop.h<=0 || crop.w>sheet.width || crop.h>sheet.height || crop.x>sheet.width-crop.w || crop.y>sheet.height-crop.h)return false;
    for(int y=0;y<270;++y)for(int x=0;x<480;++x)output[y*480+x]=sheet.data()[size_t(crop.y+y*crop.h/270)*sheet.width+crop.x+x*crop.w/480];return true;
}
}
