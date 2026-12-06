#include "decoder_session.h"
#define PSTUBE_NATIVE_BETA_UI
#include "native_service_state.h"
#include "native_presenter.h"
#include <cassert>
#include <map>
#include <vector>
#include <cstdio>
using namespace pstube_native;
static PS5_VideoBuf* registeredBuffers=nullptr;static unsigned flippedIndex=0;static bool denyNew=false;void* operator new(size_t n){assert(!denyNew);void* p=malloc(n?n:1);if(!p)abort();return p;}void operator delete(void* p)noexcept{free(p);}
static std::map<intptr_t,void*> allocations;static intptr_t nextAllocation=0;static int64_t marker=0;static unsigned changeCount=0,registeredWidth=0,registeredHeight=0;static bool rejectChange=false;static uint64_t ticks=0;
static uint64_t timer(){return ticks+=1000;}static void trace(const char*,...){}
extern "C" {
int sceVideoOutOpen(int,int,int,const void*){return 1;}void sceVideoOutClose(int){}
int sceKernelAllocateMainDirectMemory(size_t bytes,size_t,int kind,intptr_t* offset){if(bytes==8u*1024*1024 || bytes==32u*1024*1024)assert(kind==12);*offset=++nextAllocation;allocations[*offset]=nullptr;return 0;}
int sceKernelMapDirectMemory(void** output,size_t bytes,int,int,intptr_t offset,size_t){*output=calloc(1,bytes);assert(*output);allocations[offset]=*output;return 0;}
int sceKernelMunmap(void* address,size_t){for(auto& value:allocations)if(value.second==address){free(address);value.second=nullptr;return 0;}assert(false);return -1;}
int sceKernelReleaseDirectMemory(intptr_t offset,size_t){assert(allocations.count(offset) && !allocations[offset]);allocations.erase(offset);return 0;}
int sceKernelCreateEqueue(struct kevent** out,const char*){*out=reinterpret_cast<struct kevent*>(1);return 0;}int sceKernelDeleteEqueue(struct kevent*){return 0;}
int sceVideoOutAddFlipEvent(struct kevent*,int,void*){return 0;}int sceVideoOutDeleteFlipEvent(struct kevent*,int){return 0;}int sceVideoOutSetFlipRate(int,int){return 0;}
int sceKernelWaitEqueue(struct kevent*,struct kevent*,int,int* count,unsigned*){*count=1;return 0;}
int sceVideoOutSubmitFlip(int,int index,uint32_t,int64_t value){flippedIndex=unsigned(index);marker=value;return 0;}int sceVideoOutGetFlipStatus(int,void* status){static_cast<NativeFlipStatus*>(status)->words[3]=marker;return 0;}
int sceKernelUsleep(unsigned){return 0;}int sceSystemServiceHideSplashScreen(){return 0;}
void sceVideoOutSetBufferAttribute2(PS5_VideoAttr* attr,uint64_t,uint32_t,uint32_t width,uint32_t height,uint64_t,uint32_t,uint64_t){memcpy(attr->junk0,&width,4);memcpy(attr->junk0+4,&height,4);}
int sceVideoOutRegisterBuffers2(int,int,int,PS5_VideoBuf* buffers,int,PS5_VideoAttr* attr,int,void*){unsigned height=0;memcpy(&height,attr->junk0+4,4);if(rejectChange && height>1080)return -1;registeredBuffers=buffers;memcpy(&registeredWidth,attr->junk0,4);memcpy(&registeredHeight,attr->junk0+4,4);return 0;}
int sceVideoOutGetResolutionStatus(int,NativeResolutionStatus* status){status->fullWidth=3840;status->fullHeight=2160;return 0;}int sceVideoOutGetOutputStatus(int,NativeOutputStatus* status){status->dynamicRange=changeCount%2?2:1;return 0;}
int sceVideoOutSubmitChangeBufferAttribute2(int,int,PS5_VideoAttr* attr,void*){++changeCount;if(rejectChange)return -1;memcpy(&registeredWidth,attr->junk0,4);memcpy(&registeredHeight,attr->junk0+4,4);return 0;}
}
int main(){
    {
        const unsigned w=3840,h=2160,pitch=w+16;std::vector<uint16_t> planes(size_t(pitch)*h*3/2);
        unsigned state=81;for(auto& value:planes){state=1664525u*state+1013904223u;value=(state>>12)&1023;}
        ParallelPreview converter;assert(converter.start());
        for(auto dimensions:{std::make_pair(w,h),std::make_pair(901u,507u)}){
            unsigned dw=dimensions.first,dh=dimensions.second;std::vector<uint32_t> actual(size_t(dw)*dh);
            assert(converter.frame(reinterpret_cast<uint8_t*>(planes.data()),planes.size()*2,w,h,pitch*2,actual.data(),actual.size(),dw,dh,false,true));
            for(unsigned y=0;y<dh;++y)for(unsigned x=0;x<dw;++x){
                unsigned sx=uint64_t(x)*w/dw,sy=uint64_t(y)*h/dh;size_t uv=size_t(h+sy/2)*pitch+(sx&~1u);
                int luma=(int(planes[size_t(sy)*pitch+sx])-64)*1196,cb=int(planes[uv])-512,cr=int(planes[uv+1])-512;
                auto clip=[](int v){return unsigned(std::clamp((v+512)/1024,0,1023));};
                assert(actual[size_t(y)*dw+x]==(0xc0000000u|(clip(luma+1724*cr)<<20)|(clip(luma-192*cb-668*cr)<<10)|clip(luma+2200*cb)));
            }
        }
        puts("PASS: parallel HDR matched reference for every pixel of padded 2160p and scaled frames");
    }
    { NativePresenter presenter(trace,timer);assert(presenter.open());smarttube::Canvas c;presenter.bindBetaUi(&c);
      alignas(2) uint16_t sample[]={64,940,64,940,512,512};
      SceVideodec2OutputInfo pic{};pic.width=2;pic.height=2;pic.pitch=2;pic.pitch_bytes=4;pic.buffer=sample;pic.buffer_size=sizeof(sample);
      assert(presenter.frame(pic) && changeCount==1);auto* scan=static_cast<uint32_t*>(registeredBuffers[flippedIndex].data);
      assert(scan[PS5_TilePixel(0,0,3840)]==0xc0000000u && scan[PS5_TilePixel(3839,2159,3840)]==0xffffffffu);
      std::vector<uint32_t> snapshot(1920*1080);assert(presenter.saveUiFrame(snapshot.data(),snapshot.size()));
      assert(snapshot.front()==0xc0000000u && snapshot.back()==0xffffffffu);
      assert(presenter.beginBetaUi(c) && changeCount==2);pic.buffer_size--;assert(!presenter.frame(pic));
    }
{
    NativePresenter presenter(trace,timer);assert(presenter.open());smarttube::Canvas canvas;presenter.bindBetaUi(&canvas);
    presenter.configurePlayerUi(true,0,2160,60,600);presenter.setBetaDuration(600000000);
    std::vector<uint16_t> input(8*4*3/2,512);
    SceVideodec2OutputInfo pic{};pic.width=8;pic.height=4;pic.pitch=8;pic.pitch_bytes=16;pic.buffer=input.data();pic.buffer_size=input.size()*2;
    assert(presenter.frame(pic));int64_t before=marker;assert(presenter.updateTransportFocus(1) && presenter.notifyPlayerState(false));
    assert(marker==before);std::vector<uint32_t> ui(1920*1080);
    auto check=[&](bool bars,bool panel){
        assert(presenter.frame(pic));assert(presenter.saveUiFrame(ui.data(),ui.size()));
        const auto* scan=static_cast<uint32_t*>(registeredBuffers[flippedIndex].data);
        uint32_t video=pqPixel(input[0],512,512);
        for(unsigned y:{0u,117u,118u,500u,779u,780u,1079u})for(unsigned x:{0u,1239u,1240u,1919u}){
            bool opaque=(bars && (y<118 || y>=780)) || (panel && x>=1240);
            uint32_t expected=opaque?hdrUiPixel(ui[size_t(y)*1920+x]):video;
            assert(scan[PS5_TilePixel(2*x+1,2*y+1,3840)]==expected);
        }
    };
    presenter.setPlayerTime(10000000);
    NativeBufferedVideoUs.store(30000000);
    check(true,false);
    assert(ui[873*1920+70]==nativeUiPixel(0xffe53935));
    assert(ui[873*1920+120]==nativeUiPixel(NativeBufferColor));
    assert(ui[873*1920+260]!=nativeUiPixel(NativeBufferColor));
    NativeBufferedVideoUs.store(-1);
    std::fill(input.begin(),input.begin()+32,720);check(true,false);
    NativeSidePanel=2;check(true,true);ticks+=10000000;check(false,true);NativeSidePanel=0;check(false,false);
    before=marker;assert(presenter.notifyPlayerState(true) && marker>before);
    assert(presenter.beginBetaUi(canvas));puts("PASS: HDR controller updates use next video flip, cached bands and panels match UI through show/hide, paused controls flip immediately");
}
for(bool refusal:{false,true}){rejectChange=refusal;changeCount=0;{NativePresenter presenter(trace,timer);assert(presenter.open());smarttube::Canvas canvas;presenter.bindBetaUi(&canvas);assert(registeredWidth==(refusal?1920u:3840u) && registeredHeight==(refusal?1080u:2160u));
for(unsigned height:{1440u,2160u,1080u}){unsigned width=height==1440?2560:height==2160?3840:1920;std::vector<uint8_t> nv12(size_t(width)*height*3/2,128);SceVideodec2OutputInfo frame{};frame.buffer=nv12.data();frame.buffer_size=nv12.size();frame.width=width;frame.height=height;frame.pitch=frame.pitch_bytes=width;presenter.configurePlayerUi(true,0,2160,30,600);assert(presenter.frame(frame));assert(registeredHeight==(refusal?1080u:2160u));std::vector<uint32_t> capture(1920*1080);assert(presenter.saveUiFrame(capture.data(),capture.size()));assert(registeredBuffers);auto* scanout=static_cast<uint32_t*>(registeredBuffers[flippedIndex].data);assert(scanout[PS5_TilePixel(registeredWidth/2,registeredHeight/2,registeredWidth)]==capture[540*1920+960]);smarttube::Image preview;preview.width=480;preview.height=270;preview.pixels.assign(480*270,0xff112233);std::vector<uint32_t> metrics(capture.size(),nativeUiPixel(0xff080f18));char sourceLabel[80],outputLabel[80];snprintf(sourceLabel,sizeof(sourceLabel),"SOURCE %uX%u 30FPS VP9",width,height);snprintf(outputLabel,sizeof(outputLabel),"OUTPUT %uX%u SDR",registeredWidth,registeredHeight);PlayerOverlay::clippedText(metrics.data(),540,794,sourceLabel,3,660,1920,1080);PlayerOverlay::clippedText(metrics.data(),1260,794,outputLabel,3,600,1920,1080);NativeComments={{"comment-one","Viewer","Readable comment text","3","like-token","unlike-token",true}};NativeCommentsStatus="Browse comments";denyNew=true;assert(presenter.showPlayerUi(false));assert(presenter.saveUiFrame(capture.data(),capture.size()));for(unsigned y=788;y<828;++y){for(unsigned x=540;x<1200;++x)assert(capture[y*1920+x]==metrics[y*1920+x]);for(unsigned x=1260;x<1860;++x)assert(capture[y*1920+x]==metrics[y*1920+x]);}std::copy(capture.begin()+830*1920,capture.begin()+850*1920,metrics.begin()+830*1920);assert(presenter.showSeekPreview(42000000,&preview,"Ready",40));assert(presenter.saveUiFrame(capture.data(),capture.size()));for(unsigned y=830;y<850;++y)for(unsigned x=60;x<760;++x)assert(capture[y*1920+x]==metrics[y*1920+x]);assert(capture[600*1920+900]==nativeUiPixel(0xff112233));assert(presenter.showSeekPreview(80000000,nullptr,"Preview unavailable",80));for(unsigned panel:{1u,2u,3u}){NativeSidePanel=panel;assert(presenter.showTransportMenu(panel==1?11:panel==2?12:14));assert(presenter.saveUiFrame(capture.data(),capture.size()));assert(capture[100*1920+1300]==nativeUiPixel(panel==3?0xff101821:0xff080f18));if(panel==2){std::fill(metrics.begin(),metrics.end(),nativeUiPixel(0xff080f18));char decodedLabel[80];snprintf(decodedLabel,sizeof(decodedLabel),"SOURCE %uX%u 30 FPS",width,height);PlayerOverlay::text(metrics.data(),1275,120,decodedLabel,2,1920,1080);for(unsigned y=120;y<134;++y)for(unsigned x=1275;x<1850;++x)assert(capture[y*1920+x]==metrics[y*1920+x]);}}NativeSidePanel=0;assert(presenter.showTransportMenu(-1));denyNew=false;}
assert(changeCount==0);}assert(allocations.empty());}puts("PASS: actual presenter 1080/1440/2160 source to cached 4K SDR presentation, rejected-4K 1080p fallback, consistent decoded-source stats despite different selected metadata, distinct source/output pixel labels, cached controls/panels with heap allocations forbidden, flips and cleanup");}
