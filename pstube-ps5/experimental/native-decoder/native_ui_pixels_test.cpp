#include "native_ui_pixels.h"
#include <cassert>
#include <cstdio>
int main(){using namespace pstube_native;assert(nativeUiPixel(0xffff0000)==0xff0000ff);assert(nativeUiPixel(0xff0000ff)==0xffff0000);assert(nativeUiPixel(0xff00ff00)==0xff00ff00);uint32_t image[]={0xff123456,0xff123456,0xffaa5522,0xffaa5522,0xff998877,0xff998877};nativeUiRows(image,2,1,2);assert(image[0]==0xff123456 && image[2]==0xff2255aa && image[4]==0xff998877);nativeUiRows(image,2,1,2);assert(image[2]==0xffaa5522);puts("PASS: UI red/blue packing and bounded overlay rows preserve video pixels");}
