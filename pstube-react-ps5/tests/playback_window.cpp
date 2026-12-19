#include "../experimental/native-decoder/playback_window.h"
#include "../experimental/native-decoder/audio_tail_clock.h"
#include <cassert>
#include <cstdio>
#include <initializer_list>
using namespace pstube_native;

static void replay(unsigned rate,unsigned divisor,bool variable=false){
    int64_t next=0,previous=-1;
    unsigned frame=0;
    auto pts=[&](unsigned index){
        int64_t ms=(int64_t(index)*1000*divisor+rate/2)/rate;
        return (ms+(variable && index%3==1?5:0))*1000;
    };
    for(int pass=0;pass<3;++pass){
        PlaybackWindow window;
        window.configure(600);
        const int64_t start=next;
        if(start)assert(!window.boundary(start-2000000,start));
        const unsigned before=frame;
        for(;;){
            int64_t t=pts(frame);
            if(window.boundary(t,start))break;
            assert(t>=start && t>previous && t-start<600000000);
            if(frame==before)assert(t==start);
            previous=t;
            ++frame;
            assert(frame-before<=36000);
        }
        next=window.nextPts();
        assert(next==pts(frame) && next-start>=600000000 && previous-start<600000000);
        assert(next-previous<=50000);
        if(!pass && rate==30000 && divisor==1001){
            assert(frame==17983 && previous==599999000 && next==600033000);
        }
    }
}
int main(){
    for(unsigned rate:{24u,25u,30u,50u,60u})replay(rate,1);
    for(unsigned rate:{24000u,30000u,60000u})replay(rate,1001);
    replay(30,1,true);
    PlaybackWindow logged;
    logged.configure(600);
    assert(!logged.boundary(0,0) && !logged.boundary(599966000,0));
    assert(logged.boundary(600000000,0) && logged.nextPts()==600000000);
    PlaybackWindow disabled;
    assert(!disabled.boundary(0,0) && !disabled.boundary(600000000,0) && disabled.nextPts()<0);
    assert(audioPositionUs(28800000,audioClockElapsed(10000000,false,true))==600000000);
    assert(audioPositionUs(28800000,0)<600000000);
    assert(audioPositionUs(0,21333)==0);
    assert(audioPositionUs(28800000,audioClockElapsed(10000000,true,false))==600000000);
    puts("PASS: opt8 boundary, three contiguous 600 s windows, preroll, integer, fractional and variable frame timing");
}
