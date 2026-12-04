#include "native_transport_view.h"
#include "seek_cursor.h"
#include "../../src/seek_preview.h"
#include <fstream>
#include <iterator>
#include <cassert>
#include <cstdio>
int main(int argc,char** argv){assert(argc==3);using namespace pstube_native;
    SeekCursor cursor(0,120000000);cursor.move(false,true);assert(cursor.position==0);cursor.move(true,false);assert(cursor.position==10000000);cursor.move(true,true,true);assert(cursor.position==70000000);cursor.move(true,true,true);assert(cursor.position==119500000);
    SeekCursor unknown(INT64_MAX,0);unknown.move(true,true,true);assert(unknown.position==43200000000ll);
    const std::string spec="https://i.ytimg.com/sb/fixture/storyboard3_L$L/$N.jpg|48#27#100#10#10#0#default#sig|160#90#90#5#5#2000#M$M#signature";
    auto bounded=probe::SeekStoryboard::parse(spec,640,480,300000);assert(bounded.valid() && bounded.level==0 && bounded.width==48 && bounded.interval==3000);auto frame=bounded.at(150);assert(frame.index==50 && frame.crop.x==0 && frame.crop.y==135);assert(bounded.at(300).index==99);assert(probe::SeekStoryboard::parse(spec).level==1);
    smarttube::Canvas canvas;std::ifstream file(argv[1],std::ios::binary);std::vector<unsigned char> font((std::istreambuf_iterator<char>(file)),{});assert(canvas.loadFontMemory(font.data(),font.size()) && canvas.loadIcons()==27);std::vector<uint32_t> pixels(1920*1080,0xff112233);canvas.surface({pixels.data(),1920,1080,1920});smarttube::Video video;video.title="PStube native seek preview";
    smarttube::Image image;image.width=480;image.height=270;image.pixels.assign(480*270,0xff2266aa);drawNativeSeekView(canvas,video,130000000,300000000,&image,"",129);assert(pixels[650*1920+960]==0xff2266aa && pixels[650*1920+100]!=0xff2266aa && pixels[500*1920+100]==0xff112233);
    drawNativeSeekView(canvas,video,1000000,300000000,&image,"",0);assert(pixels[650*1920+960]==0xff2266aa && pixels[650*1920+100]!=0xff2266aa);
    FILE* output=fopen(argv[2],"wb");assert(output);fprintf(output,"P6\n1920 1080\n255\n");for(auto color:pixels){unsigned char rgb[]={static_cast<unsigned char>(color>>16),static_cast<unsigned char>(color>>8),static_cast<unsigned char>(color)};assert(fwrite(rgb,1,3,output)==3);}assert(!fclose(output));canvas.rect(0,0,1920,1080,0xff112233);drawNativeTransport(canvas,true,1);drawNativeQualityView(canvas,2);assert(pixels[10*1920+100]==0xff112233 && pixels[550*1920+1850]==0xff216fb3);puts("PASS: bounded/accelerated seek cursor, low-memory storyboard timing/crops, preview and transport icon layout");
}
