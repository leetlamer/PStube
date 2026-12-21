#include "../experimental/native-decoder/native_menu_input.h"
#include <cassert>
namespace pstube_native {using Log=void(*)(const char*,...);}
#include "../experimental/native-decoder/native_remote_input.h"
using namespace pstube_native;

static PS5_PadData state{};
int scePadGetHandle(int,int,int){return 1;}
int scePadOpen(int,int,int,void*){return 1;}
int scePadReadState(int,PS5_PadData* output){*output=state;return 0;}
int scePadClose(int){return 0;}
static void quiet(const char*,...){}

static void testBack(){
    using Result=ExitPrompt::Result;
    NativeRemoteInput remote;
    remote.open(quiet);
    state.connected=1;
    ExitPrompt prompt;
    uint32_t previous=0;
    auto poll=[&](uint64_t time,unsigned code,uint32_t pad=0,bool browse=true){
        state.unknown[3]=code;
        state.buttons=pad;
        const auto buttons=remote.read(quiet);
        const auto pressed=buttons&~previous;
        previous=buttons;
        return prompt.update(pressed,time,browse && !remote.stopPressed());
    };
    assert(poll(0,15)==Result::Pass);
    assert(poll(100000,15)==Result::Pass && !prompt.open());
    poll(200000,0);
    assert(poll(1500000,15)==Result::Opened && prompt.open() && !prompt.yesSelected());
    assert(poll(1600000,15)==Result::Handled);
    assert(poll(1700000,13)==Result::Cancelled && !prompt.open());
    assert(poll(1800000,15)==Result::Pass);
    poll(1900000,0);
    assert(poll(3300001,15)==Result::Pass); // expired
    assert(poll(3400000,0,PS5_PAD_BUTTON_DOWN)==Result::Pass);
    assert(poll(3500000,15)==Result::Pass);
    poll(3600000,0);
    assert(poll(3700000,15)==Result::Opened);
    assert(poll(3800000,0,PS5_PAD_BUTTON_LEFT)==Result::Handled && prompt.yesSelected());
    assert(poll(3900000,15)==Result::Cancelled);
    poll(4000000,0);
    assert(poll(4100000,25)==Result::Pass); // Stop also maps to Circle.
    poll(4200000,0);
    assert(poll(4300000,15)==Result::Pass);
    poll(4400000,0);
    assert(poll(4500000,15,0,false)==Result::Pass);
    poll(4600000,0);
    assert(poll(4700000,15)==Result::Pass);
    poll(4800000,0);
    assert(poll(4900000,15)==Result::Opened && !prompt.yesSelected());
    poll(5000000,0,PS5_PAD_BUTTON_LEFT);
    poll(5100000,0,PS5_PAD_BUTTON_RIGHT);
    assert(!prompt.yesSelected());
    poll(5200000,0,PS5_PAD_BUTTON_LEFT);
    assert(poll(5300000,13)==Result::Confirmed);
    assert(!closeSponsorPage(0) && !closeSponsorPage(PS5_PAD_BUTTON_DOWN));
    for(unsigned code:{13,15}){
        state.buttons=0;
        state.unknown[3]=code;
        assert(closeSponsorPage(remote.read(quiet)));
    }
    remote.close();
}

static void testSeeking(){
    for(uint32_t key:{PS5_PAD_BUTTON_LEFT,PS5_PAD_BUTTON_RIGHT,PS5_PAD_BUTTON_L2,PS5_PAD_BUTTON_R2}){
        SeekRepeat repeat(key,0);
        assert(!repeat.update(key,0) && !repeat.update(key,399999));
        assert(repeat.update(key,400000)==key);
        uint64_t last=400000,interval=400000;
        unsigned steps=0;
        for(uint64_t now=405000;now<=6000000;now+=5000){
            const auto next=repeat.update(key,now);
            if(!next)continue;
            assert(next==key && now-last>=125000 && now-last<=interval);
            interval=now-last;
            last=now;
            ++steps;
        }
        assert(interval==125000 && steps>15);
        assert(repeat.update(key,10000000)==key && !repeat.update(key,10000001));
        assert(!repeat.update(0,10100000) && !repeat.update(0,10200000));
        assert(repeat.update(key,10300000)==key);
        assert(!repeat.update(key,10699999));
        const uint32_t opposite=key==PS5_PAD_BUTTON_LEFT?PS5_PAD_BUTTON_RIGHT:PS5_PAD_BUTTON_LEFT;
        assert(repeat.update(opposite,10700000)==opposite);
        assert(!repeat.update(opposite,11099999));
        assert(!repeat.update(key|opposite,11100000));
        assert(!repeat.update(PS5_PAD_BUTTON_CROSS,11200000));
    }
}
int main(){testBack();testSeeking();}
