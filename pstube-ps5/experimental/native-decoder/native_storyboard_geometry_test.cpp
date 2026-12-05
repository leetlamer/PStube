#include "native_jpeg.h"
#include "native_preview_pixels.h"
#include <fstream>
#include <iterator>
#include <cassert>
#include <cstdio>
#include <cstdarg>
static void trace(const char* f,...){va_list a;va_start(a,f);vprintf(f,a);puts("");va_end(a);fflush(stdout);}
int main(int argc,char** argv){assert(argc==2);std::ifstream file(argv[1],std::ios::binary);std::vector<char> bytes((std::istreambuf_iterator<char>(file)),{});auto owner=std::make_shared<std::vector<uint32_t>>(795*445+2,0x12345678);assert(!pstube_native::decodeNativeJpeg(bytes.data(),bytes.size(),trace,owner->data()+1,795*445,owner,{},795,445,true));auto sheet=pstube_native::decodeNativeJpeg(bytes.data(),bytes.size(),trace,owner->data()+1,795*445,owner,{},795,445,false,100,true);assert(sheet && owner->front()==0x12345678 && owner->back()==0x12345678);std::vector<uint32_t> preview(480*270);assert(pstube_native::nativePreviewPixels(*sheet,{318,178,159,89},preview.data(),preview.size()));auto red=preview[135*480+240];assert(((red>>16)&255)>200 && (red&255)<40);assert(pstube_native::nativePreviewPixels(*sheet,{0,0,159,89},preview.data(),preview.size()));auto blue=preview[135*480+240];assert((blue&255)>200 && ((blue>>16)&255)<40);puts("PASS: actual 800x450 JPEG fits declared 795x445 storyboard grid; correct distant cell previews and output guards");}
