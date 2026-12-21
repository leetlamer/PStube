#include "../experimental/native-decoder/loading_indicator.h"
#include <cassert>
#include <chrono>
#include <cstdio>
#include <thread>
#include <vector>

using namespace pstube_native;
static uint64_t micros(){
    return std::chrono::duration_cast<std::chrono::microseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count();
}
static int waitUs(unsigned us){
    std::this_thread::sleep_for(std::chrono::microseconds(us));
    return 0;
}
struct Frames {
    std::atomic<unsigned> count{0};
    bool fail=false;
    static bool draw(void* owner,uint64_t,bool clear){
        auto& frames=*static_cast<Frames*>(owner);
        assert(clear==(frames.count.load()<2));
        ++frames.count;
        return !frames.fail;
    }
};
int main(int argc,char** argv){
    for(unsigned height:{1080,1440,2160}){
        const unsigned width=height*16/9;
        const size_t words=tiledWords(width,height);
        constexpr uint32_t guard=0x43878783u;
        std::vector<uint32_t> frame(words+2,guard);
        uint32_t* pixels=frame.data()+1;
        assert(!drawLoadingRing(pixels,words-1,width,height,false,0,true));
        for(bool hdr:{false,true}){
            const uint32_t black=hdr?0xc0000000u:0xff000000u;
            const int extent=height/18;
            for(unsigned i=0;i<12;++i){
                assert(drawLoadingRing(pixels,words,width,height,hdr,i*100000,i==0));
                assert(frame.front()==guard && frame.back()==guard);
                assert(pixels[PS5_TilePixel(width/2,height/2,width)]==black);
                assert(pixels[0]==black);
                unsigned lit=0;
                long horizontal=0,vertical=0;
                for(int y=-extent;y<extent;++y)for(int x=-extent;x<extent;++x){
                    auto pixel=pixels[PS5_TilePixel(width/2+x,height/2+y,width)];
                    if(pixel==black)continue;
                    ++lit;horizontal+=x;vertical+=y;
                    const double radius=std::sqrt(x*x+y*y)*1080.0/height;
                    assert(radius>34 && radius<48);
                }
                assert(lit>100);
                if(!i)assert(vertical<0 && std::abs(horizontal)<int(lit));
                if(i==2)assert(horizontal>0 && std::abs(vertical)<int(lit));
                if(!hdr && height==1080 && argc==2 && i==3){
                    FILE* output=fopen(argv[1],"wb");
                    assert(output);fprintf(output,"P6\n160 160\n255\n");
                    for(int y=-80;y<80;++y)for(int x=-80;x<80;++x){
                        auto pixel=pixels[PS5_TilePixel(width/2+x,height/2+y,width)];
                        for(int channel=0;channel<3;++channel)fputc(pixel&255,output);
                    }
                    fclose(output);
                }
            }
        }
    }
    assert(nativeWorkerAttributes.prepare());
    LoadingIndicator indicator;
    Frames frames;
    assert(indicator.start(&frames,Frames::draw,micros,waitUs,500000));
    assert(indicator.stop() && !frames.count);
    for(bool fail:{false,true,false}){
        frames.count=0;frames.fail=fail;
        assert(indicator.start(&frames,Frames::draw,micros,waitUs,0));
        assert(indicator.start(&frames,Frames::draw,micros,waitUs,0));
        uint64_t deadline=micros()+2000000;
        while(frames.count<(fail?1:4) && micros()<deadline)waitUs(5000);
        assert(indicator.stop()!=fail);
        const auto finalCount=frames.count.load();
        assert(finalCount>=(fail?1:4) && indicator.frameCount()==(fail?0:finalCount));
        waitUs(50000);
        assert(frames.count==finalCount && indicator.stop());
    }
    puts("PASS: centered rotating ring, bounds, 1080p/1440p/2160p SDR/HDR, delay, worker handoff and error shutdown");
}
