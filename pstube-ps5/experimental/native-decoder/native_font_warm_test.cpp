#include "../../src/shared/app_ui.h"
#include <fstream>
#include <iterator>
#include <cassert>
#include <cstdlib>
#include <cstdio>
static bool fail=false;
void* pstubeUiGlyphMalloc(size_t n){return fail?nullptr:malloc(n);}
int main(int argc,char** argv){assert(argc==2);std::ifstream file(argv[1],std::ios::binary);std::vector<unsigned char> bytes((std::istreambuf_iterator<char>(file)),{});smarttube::Canvas canvas;assert(canvas.loadFontMemory(bytes.data(),bytes.size()));std::vector<uint32_t> pixels(640*160,0xff000000);canvas.surface({pixels.data(),640,160,640});canvas.warmText("Loading Video 123",25);canvas.text("Loading Video 123",0,0,25,0xffffffff,640);auto expected=pixels;assert(expected!=std::vector<uint32_t>(640*160,0xff000000));fail=true;std::fill(pixels.begin(),pixels.end(),0xff000000);canvas.text("Loading Video 123",0,0,25,0xffffffff,640);assert(pixels==expected);canvas.text("Z",0,60,35,0xffffffff,640);puts("PASS: prewarmed glyphs render unchanged when raster allocations fail; uncached glyph failure is safe");}
