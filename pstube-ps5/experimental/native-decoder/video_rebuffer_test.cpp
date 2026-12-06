#include <cassert>
#include <cstdint>
#include <cstdio>
int sceKernelUsleep(unsigned){return 0;}
using Log=void (*)(const char*,...);
#include "video_rebuffer.h"
static uint64_t now=0;
uint64_t clockUs(){return now+=1000;}
void log(const char*,...){}
struct Queue {unsigned calls=0;int readiness(unsigned){return ++calls>1?1:0;}};
struct Audio {bool held=false;unsigned pauses=0,resumes=0;bool requestPause(bool p){held=p;if(p)++pauses;else ++resumes;return true;}bool pauseStatus(uint64_t& f){f=0;return held;}};
struct Delivery {unsigned calls=0;bool fail=false;static int ready(void* p){auto& d=*static_cast<Delivery*>(p);++d.calls;return d.fail?-1:d.calls>=12?1:0;}};
int main(){using namespace pstube_native;Queue q;Audio a;Delivery d;VideoRebufferStats s;
assert(waitForVideoBuffer(q,a,log,clockUs,6,s,Delivery::ready,&d));assert(d.calls==12 && !a.held && a.pauses==1 && a.resumes==1 && s.events==1);
Queue failed;Delivery bad;bad.fail=true;assert(!waitForVideoBuffer(failed,a,log,clockUs,6,s,Delivery::ready,&bad));assert(!a.held && a.resumes==2);
Queue ready;ready.calls=2;unsigned calls=d.calls;assert(waitForVideoBuffer(ready,a,log,clockUs,6,s,Delivery::ready,&d));assert(d.calls==calls && a.pauses==2);
Queue brief;Audio uninterrupted;VideoRebufferStats transient;
assert(waitForVideoBuffer(brief,uninterrupted,log,clockUs,3,transient,nullptr,nullptr,3000));
assert(transient.briefWaits==1 && !transient.events && !uninterrupted.pauses);
VideoRebufferStats recovery;
recovery.begin(1000);assert(!recovery.deliverySeconds);
recovery.lastResumeUs=1000000;recovery.lastWaitUs=750000;
recovery.begin(1500000);assert(recovery.deliverySeconds==3);
recovery.lastResumeUs=2500000;recovery.begin(3200000);assert(recovery.deliverySeconds==5);
recovery.begin(35000000);assert(!recovery.deliverySeconds);
recovery.lastResumeUs=36000000;recovery.lastWaitUs=20000;
recovery.begin(37000000);assert(!recovery.deliverySeconds);
puts("PASS: depleted video waits for compressed reserve, delivery failure releases audio, healthy playback is not delayed");}
