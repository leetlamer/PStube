#include "player_overlay.h"
#include <assert.h>
#include <vector>
using namespace pstube_native;
int main(int argc,char** argv){
    assert(argc==2);constexpr unsigned w=1920,h=1080;std::vector<uint32_t> pixels(size_t(w)*h+2,0xff393129);pixels.front()=pixels.back()=0x12345678;
    PlayerOverlay ui;ui.enabled=true;ui.sourceUs=147000000;ui.startUs=130000000;ui.height=2160;ui.fps=60;
    assert(!ui.visible(100));ui.show(100,false);assert(ui.visible(100) && !ui.visible(5000100));ui.show(100,true);assert(ui.visible(9000000));ui.draw(pixels.data()+1,w,h,9000000);assert(pixels.front()==0x12345678 && pixels.back()==0x12345678);
    FILE* file=fopen(argv[1],"wb");assert(file);fprintf(file,"P6\n%u %u\n255\n",w,h);for(size_t i=1;i<=size_t(w)*h;++i){unsigned char rgb[]={static_cast<unsigned char>(pixels[i]&255),static_cast<unsigned char>((pixels[i]>>8)&255),static_cast<unsigned char>((pixels[i]>>16)&255)};assert(fwrite(rgb,1,3,file)==3);}assert(!fclose(file));
    ui.show(9000000,false);assert(ui.visible(9000000) && !ui.visible(14000000));ui.draw(pixels.data()+1,320,200,9000000);assert(pixels.front()==0x12345678 && pixels.back()==0x12345678);puts("PASS: overlay bounds, numeric metrics, timeout, paused visibility and resume timeout");
}
