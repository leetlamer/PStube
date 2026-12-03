#include "native_jpeg.h"
#include "native_ui_pixels.h"
#include <fstream>
#include <iterator>
#include <cassert>
#include <cstdio>
int main(int argc,char** argv){assert(argc==2);std::ifstream f(argv[1],std::ios::binary);std::vector<char> bytes((std::istreambuf_iterator<char>(f)),{});auto image=pstube_native::decodeNativeJpeg(bytes.data(),bytes.size());assert(image);for(unsigned y:{0u,135u,269u})for(unsigned x:{0u,240u,479u}){auto color=image->data()[y*480+x];unsigned red=(color>>16)&255,blue=color&255;assert(red>200 && blue<40);auto packed=pstube_native::nativeUiPixel(color);assert((packed&255)>200 && ((packed>>16)&255)<40);}puts("PASS: padded480x360 JPEG fills16:9 card with red preserved in native display byte order");}
