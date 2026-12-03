#include "native_jpeg.h"
#include <fstream>
#include <iterator>
#include <cassert>
#include <cstdio>
int main(int argc,char** argv){assert(argc==2);std::ifstream file(argv[1],std::ios::binary);std::vector<char> bytes((std::istreambuf_iterator<char>(file)),{});auto owner=std::make_shared<std::vector<uint32_t>>(480*270+2,0x12345678);auto image=pstube_native::decodeNativeJpeg(bytes.data(),bytes.size(),nullptr,owner->data()+1,480*270,owner,{240,0,240,135});assert(image);auto color=image->data()[135*480+240];assert((color&255)>200 && ((color>>16)&255)<40);assert(owner->front()==0x12345678 && owner->back()==0x12345678);assert(!pstube_native::decodeNativeJpeg(bytes.data(),bytes.size(),nullptr,owner->data()+1,480*270,owner,{470,0,100,100}));puts("PASS: JPEG storyboard cell crop uses correct tile, preserves external guards, rejects out-of-range cells");}
