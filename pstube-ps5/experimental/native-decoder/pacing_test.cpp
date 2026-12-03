#include "frame_pacing.h"
#include <assert.h>
#include <stdio.h>
#include <initializer_list>
using namespace pstube_native;
int main() {
    assert(cadenceGapThreshold(24)==62500 && cadenceGapThreshold(25)==60000 && cadenceGapThreshold(30)==50000 && cadenceGapThreshold(60)==25000 && cadenceGapThreshold(0)==25000);
    FramePacing p;
    for(uint64_t i=0;i<1800;++i) assert(p.deadline(1000000+i*17000)==1000000+i*1000000/60);
    p.reset();assert(p.deadline(0)==0);assert(p.deadline(999999)==16666);
    assert(p.deadline(999999)==33333); // A late frame does not reset timeline.
    p.reset();assert(p.deadline(9000000)==9000000);assert(p.deadline(9000010)==9016666);
    for(unsigned fps:{24u,30u,60u}){p.configure(fps,true);assert(p.framesPerSecond()>fps-0.1 && p.framesPerSecond()<fps);for(uint64_t i=0;i<10000;++i)assert(p.deadline(1000000)==1000000+i*1000000ull*1001/(fps*1000));p.configure(fps,false);assert(p.framesPerSecond()==fps);}
    NativeFlipStatus status;for(unsigned i=0;i<16;++i) status.words[i]=i;
    assert(status.intact() && status.marker()==3);status.guard[1]=0;assert(!status.intact());
    puts("PASS: 60fps absolute deadlines, late-frame debt, zero clock origin and reset");
}
