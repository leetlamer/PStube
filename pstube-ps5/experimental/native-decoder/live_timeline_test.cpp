#include "live_timeline.h"
#include <cassert>
#include <cstdio>
int main(){using namespace pstube_native;assert(liveWrappedPts(-1000)==LivePtsPeriod-1000);assert(liveUnwrapPts(100000,LivePtsPeriod-100000)==LivePtsPeriod+100000);assert(liveUnwrapPts(LivePtsPeriod-100000,100000)==-100000);assert(liveAudioTrim(0,500000,1024)==1024);assert(liveAudioTrim(1000000,1001000,1024)==48);assert(liveAudioTrim(1000000,1000000,1024)==0);assert(liveAudioTrim(2000000,1000000,1024)==0);puts("PASS: MPEG-TS wrap alignment and precise leading-audio sample trimming");}
