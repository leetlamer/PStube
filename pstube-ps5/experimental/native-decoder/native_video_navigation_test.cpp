#include "native_service_state.h"
#include <cassert>
#include <cstdarg>
#include <cstdio>
#include <cstring>

using Log=void(*)(const char*,...);
constexpr unsigned PS5_PAD_BUTTON_CROSS=0x4000,PS5_PAD_BUTTON_CIRCLE=0x2000,PS5_PAD_BUTTON_OPTIONS=8;
constexpr unsigned PS5_PAD_BUTTON_TRIANGLE=0x1000,PS5_PAD_BUTTON_SQUARE=0x8000;
constexpr unsigned PS5_PAD_BUTTON_LEFT=0x80,PS5_PAD_BUTTON_RIGHT=0x20,PS5_PAD_BUTTON_UP=0x10,PS5_PAD_BUTTON_DOWN=0x40;
constexpr unsigned PS5_PAD_BUTTON_L2=0x100,PS5_PAD_BUTTON_R2=0x200;
struct PS5_PadData{uint32_t buttons=0;bool connected=true;};
static uint32_t held=0;
static uint64_t now=1000;
static int focus=-1;
static int64_t positionUs=0;
uint64_t timer(){return now;}
void quiet(const char*,...){}
int scePadInit(){return 0;}
int scePadGetHandle(int,int,int){return 1;}
int scePadOpen(int,int,int,void*){return 1;}
int scePadClose(int){return 0;}
int scePadReadState(int,PS5_PadData* state){state->buttons=held;return 0;}
int sceKernelUsleep(unsigned us){now+=us;return 0;}
struct MediaPcm{
    bool paused=false;
    bool requestPause(bool value){paused=value;return true;}
    bool pauseStatus(uint64_t& frames){frames=0;return paused;}
    bool unhealthy(){return false;}
};
#include "native_controls.h"

int main(){
    using namespace pstube_native;
    NativeVideoNavigation list;
    std::vector<smarttube::Video> cards(5);
    cards[0].id="abcdefghijk";cards[1].id="bad id!!!!!";
    cards[2].id="middle00000";cards[3].id="channel0000";cards[3].browseId="UCchannel";cards[4].id="last0000000";
    auto videoAction=+[](void* ctx,bool back,bool second){
        return static_cast<NativeVideoNavigation*>(ctx)->press(back,NativeLiveMode,positionUs,second);
    };
    NativeControls controls(quiet,timer);MediaPcm audio;assert(controls.open(1));
    controls.setDialogs(+[](void*,bool forward,bool fast){assert(fast);return forward?2:3;},nullptr,&list);
    controls.setTransport(+[](void*,int selected){focus=selected;return true;});
    controls.enableSeeking();
    auto start=[&](size_t selected){
        list.selectListPosition(cards,selected);controls.setVideoNavigation(videoAction);held=0;controls.begin();focus=-1;
    };
    auto press=[&](uint32_t key){
        held=0;assert(controls.update(audio,1)==0);held=key;return controls.update(audio,1);
    };
    start(2);positionUs=1500000;
    assert(press(PS5_PAD_BUTTON_DOWN)==0 && focus==1);
    assert(press(PS5_PAD_BUTTON_LEFT)==0 && focus==0);
    assert(press(PS5_PAD_BUTTON_CROSS)==3 && list.destination==SIZE_MAX);
    now+=20000000; // The restart took longer than the second-press window.
    controls.begin();assert(controls.update(audio,1)==0 && focus==0 && list.destination==SIZE_MAX);
    positionUs=15000000; // Even an automatically skipped intro must allow the second press.
    assert(press(PS5_PAD_BUTTON_CROSS)==1 && list.destination==0);
    for(unsigned mode=0;mode<3;++mode)assert(list.nextAfterPlayback(2,false,mode)==0);

    start(2);assert(press(PS5_PAD_BUTTON_DOWN)==0 && press(PS5_PAD_BUTTON_RIGHT)==0 && focus==2);
    assert(press(PS5_PAD_BUTTON_CROSS)==1 && list.destination==4);
    for(unsigned mode=0;mode<3;++mode)assert(list.nextAfterPlayback(2,false,mode)==4);
    start(4);assert(press(PS5_PAD_BUTTON_DOWN)==0 && press(PS5_PAD_BUTTON_RIGHT)==0);
    assert(press(PS5_PAD_BUTTON_CROSS)==0 && list.destination==SIZE_MAX);
    assert(press(PS5_PAD_BUTTON_R2)==2 && press(PS5_PAD_BUTTON_L2)==3);
    start(0);positionUs=32000000;
    assert(press(PS5_PAD_BUTTON_DOWN)==0 && press(PS5_PAD_BUTTON_LEFT)==0 && press(PS5_PAD_BUTTON_CROSS)==3);
    controls.begin();assert(controls.update(audio,1)==0);
    positionUs=100000;assert(press(PS5_PAD_BUTTON_CROSS)==0 && list.destination==SIZE_MAX);
    now+=11000000;positionUs=11100000;
    assert(press(PS5_PAD_BUTTON_DOWN)==0 && press(PS5_PAD_BUTTON_CROSS)==3);

    start(2);NativeLiveMode=true;
    assert(press(PS5_PAD_BUTTON_DOWN)==0 && press(PS5_PAD_BUTTON_LEFT)==0 && press(PS5_PAD_BUTTON_CROSS)==1);
    assert(list.destination==0);
    start(2);assert(list.nextAfterPlayback(2,false,0)==SIZE_MAX);
    assert(list.nextAfterPlayback(2,true,0)==4 && list.nextAfterPlayback(2,true,1)==2 && list.nextAfterPlayback(2,true,2)==SIZE_MAX);
    puts("PASS: controller next, restart then previous, slow restart, held input, list boundaries, live navigation, trigger seeking and end modes");
}
