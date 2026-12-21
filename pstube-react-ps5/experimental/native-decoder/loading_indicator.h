#pragma once
#include "../../src/tile.h"
#include "native_hdr10.h"
#include "native_worker_attributes.h"
#include <atomic>
#include <cmath>

namespace pstube_native {
// The two registered buffers are cleared once each. Subsequent flips touch
// only the ring, leaving the decoder, UI canvas and tiler available for setup.
inline bool drawLoadingRing(uint32_t* pixels,size_t words,unsigned width,unsigned height,
                            bool hdr,uint64_t elapsedUs,bool clear){
    if(!pixels || width<256 || width>3840 || height<144 || height>2160 ||
       width%4 || tiledWords(width,height)>words)return false;
    const uint32_t black=hdr?0xc0000000u:0xff000000u;
    if(clear)std::fill_n(pixels,tiledWords(width,height),black);
    constexpr double pi=3.141592653589793;
    const double scale=height/1080.0;
    const double radius=41.0*scale,halfStroke=3.6*scale;
    const int extent=int(radius+halfStroke+2);
    if(2*extent>int(width) || 2*extent>int(height))return false;
    // Smoothly vary the arc length while both rounded ends move clockwise.
    const double phase=(elapsedUs%2400000)*(2*pi/2400000.0);
    const double angle=phase*3-pi/2;
    const double halfSweep=1.6-1.13*std::cos(phase*2);
    const double dx=std::cos(angle),dy=std::sin(angle);
    const double tipX=radius*std::cos(halfSweep),tipY=radius*std::sin(halfSweep);
    const double inner=radius-halfStroke-1,outer=radius+halfStroke+1;
    for(int y=-extent;y<extent;++y){
        for(int x=-extent;x<extent;++x){
            const double u=x+.5,v=y+.5,r2=u*u+v*v;
            if(r2<inner*inner || r2>outer*outer)continue;
            const double distance=std::sqrt(r2);
            const double along=u*dx+v*dy,across=std::abs(v*dx-u*dy);
            const double a=along-tipX,b=across-tipY;
            const double error=along*radius>=distance*tipX ?
                std::abs(distance-radius):std::sqrt(a*a+b*b);
            const auto intensity=unsigned(255*std::clamp(halfStroke+.5-error,0.0,1.0)+.5);
            const uint32_t rgba=0xff000000u | intensity*0x010101u;
            const auto index=PS5_TilePixel(unsigned(int(width/2)+x),unsigned(int(height/2)+y),width);
            if(index>=words)return false;
            pixels[index]=hdr?hdrUiPixel(rgba):rgba;
        }
    }
    return true;
}

// One worker owns scanout while the main thread opens the media. The owner
// joins it before using either buffer, changing display attributes or exiting.
class LoadingIndicator {
    using Frame=bool(*)(void*,uint64_t,bool);
    void* owner=nullptr;
    Frame render=nullptr;
    uint64_t (*clockUs)()=nullptr;
    int (*sleepUs)(unsigned)=nullptr;
    pthread_t worker{};
    std::atomic<bool> cancel{false},done{false};
    bool active=false,ok=true;
    uint64_t begin=0;
    unsigned frames=0;
    static void* entry(void* context){
        auto& self=*static_cast<LoadingIndicator*>(context);
        uint64_t due=self.begin;
        while(!self.cancel.load()){
            const auto now=self.clockUs();
            if(now<due){
                if(self.sleepUs(unsigned(std::min<uint64_t>(due-now,4000))))break;
                continue;
            }
            if(!self.render(self.owner,now-self.begin,self.frames<2)){
                self.ok=false;
                break;
            }
            ++self.frames;
            due=now+33333;
        }
        self.done.store(true);
        return nullptr;
    }
public:
    bool running()const{return active;}
    unsigned frameCount()const{return active?0:frames;}
    bool start(void* context,Frame draw,uint64_t (*clock)(),int (*sleep)(unsigned),unsigned delayUs){
        if(active)return true;
        if(!context || !draw || !clock || !sleep)return false;
        cancel=false;done=false;ok=true;frames=0;
        owner=context;render=draw;clockUs=clock;sleepUs=sleep;begin=clock()+delayUs;
        const auto* attrs=nativeWorkerAttributes.get();
        active=attrs && pthread_create(&worker,attrs,entry,this)==0;
        // A shortage of worker resources must not prevent playback.
        return active || render(owner,0,true);
    }
    bool stop(){
        if(!active)return true;
        cancel=true;
        if(pthread_join(worker,nullptr)!=0){
            while(!done.load())sleepUs(1000);
            ok=false;
        }
        active=false;
        return ok;
    }
    ~LoadingIndicator(){stop();}
};
}
