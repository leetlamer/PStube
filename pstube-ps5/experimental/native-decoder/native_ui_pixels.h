#pragma once
#include <stdint.h>
#include <stddef.h>
namespace pstube_native {
inline uint32_t nativeUiPixel(uint32_t color) {return (color&0xff00ff00u)|((color&0xff0000u)>>16)|((color&0xffu)<<16);}
inline void nativeUiRows(uint32_t* pixels,unsigned width,unsigned begin,unsigned end) {
    for(size_t i=size_t(begin)*width;i<size_t(end)*width;++i)pixels[i]=nativeUiPixel(pixels[i]);
}
}
