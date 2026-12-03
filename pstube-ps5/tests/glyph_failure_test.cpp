#include "shared/app_ui.h"
#include <cassert>
#include <cstdlib>
#include <cstdio>
static bool fail=false;
void* pstubeUiGlyphMalloc(size_t bytes){return fail?nullptr:malloc(bytes);}
int main(int argc,char** argv){assert(argc==2);smarttube::Canvas c;assert(c.loadFont(argv[1]));std::vector<uint32_t> pixels(1920*1080,0xff102030);c.surface({pixels.data(),1920,1080,1920});fail=true;c.text("Allocation failure must not read missing glyph pixels",40,40,32,0xffffffff);c.marquee("Another title",50,90,24,0xffffffff,300,2);for(auto p:pixels)assert(p==0xff102030);puts("PASS: failed glyph bitmap allocation leaves safe empty glyphs in text and marquee");}
