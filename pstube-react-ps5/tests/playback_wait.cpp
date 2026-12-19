#include <atomic>
#include <cassert>
#include <chrono>
#include <cstdio>
#include <cstdint>
#include <thread>

using Log=void(*)(const char*,...);
static void quiet(const char*,...){}
static uint64_t nowUs(){
    using namespace std::chrono;
    return duration_cast<microseconds>(steady_clock::now().time_since_epoch()).count();
}
static int sceKernelUsleep(unsigned delay){
    std::this_thread::sleep_for(std::chrono::microseconds(delay));
    return 0;
}
constexpr int PS5_USER_ID_SYSTEM=0;
static int sceAudioOutInit(){return 0;}
static int sceAudioOutOpen(int,int,int,int,int,int){return 1;}
static int sceAudioOutOutput(int,const void*){return 0;}
static int sceAudioOutClose(int){return 0;}
#include "../experimental/native-decoder/media_pcm.h"
#include "../experimental/native-decoder/video_rebuffer.h"
using namespace pstube_native;

static int16_t samples[8*2048]{};
template<typename Condition> static void awaitCondition(Condition predicate){
    auto start=nowUs();
    while(!predicate()){
        assert(nowUs()-start<1000000);
        sceKernelUsleep(500);
    }
}
struct Input {
    MediaPcm& audio;
    int action;
    unsigned calls=0;
    std::thread::id owner=std::this_thread::get_id();
    static int poll(void* ptr){
        auto& self=*static_cast<Input*>(ptr);
        assert(self.owner==std::this_thread::get_id());
        assert(!self.audio.unhealthy()); // Also verifies the callback runs outside the PCM lock.
        if(++self.calls==1){
            assert(self.audio.requestPause(true));
            uint64_t accepted=0;
            awaitCondition([&]{return self.audio.pauseStatus(accepted);});
            assert(self.audio.requestPause(false));
            return 0;
        }
        return self.action;
    }
};
struct Empty {
    int readiness(unsigned){return 0;}
};
int main(){
    assert(nativeWorkerAttributes.prepare());
    {
        MediaPcm pcm(quiet,nowUs);
        pcm.configureSampleClock(true);
        assert(pcm.openTimedSink() && pcm.write(samples,1024) && pcm.endInput() && pcm.start());
        uint64_t target=0,start=nowUs();
        // Replay the last block of opt7. The requested picture was 64.001 ms past audio.
        assert(pcm.videoTarget(21333+64001,target,true));
        assert(nowUs()-start>=85334 && nowUs()-start<500000);
        assert(pcm.finish(true));
    }
    for(int action:{1,2,3,4,6}){
        MediaPcm pcm(quiet,nowUs);
        pcm.configureSampleClock(true);
        assert(pcm.openTimedSink() && pcm.write(samples,1024) && pcm.start());
        Input input{pcm,action};
        PlaybackWait controls{Input::poll,&input};
        uint64_t target=0,start=nowUs();
        assert(!pcm.videoTarget(500000,target,false,&controls));
        assert(controls.action==action && controls.polls==2 && nowUs()-start<500000);
        assert(pcm.finish(false));
    }
    {
        MediaPcm pcm(quiet,nowUs);
        pcm.configureSampleClock(true);
        assert(pcm.openTimedSink() && pcm.write(samples,8192) && pcm.start());
        Input input{pcm,2};
        PlaybackWait controls{Input::poll,&input};
        Empty queue;
        VideoRebufferStats stats;
        MediaPcm::BufferHold hold{pcm};
        assert(!waitForVideoBuffer(queue,hold,quiet,nowUs,3,stats,nullptr,nullptr,0,&controls));
        assert(controls.action==2 && controls.polls==2 && stats.waitUs<500000);
        assert(!pcm.isPaused() && pcm.finish(true));
    }
    {
        MediaPcm pcm(quiet,nowUs);
        pcm.configureSampleClock(true);
        assert(pcm.openTimedSink() && pcm.write(samples,1024) && pcm.start());
        unsigned buffered=0;uint64_t gaps=0;
        awaitCondition([&]{pcm.debugMetrics(buffered,gaps);return gaps==1;});
        assert(pcm.write(samples,6*1024));
        uint64_t target=0;
        assert(pcm.videoTarget(80000,target));
        assert(pcm.endInput() && pcm.finish(true));
    }
    for(int i=0;i<32;++i){
        MediaPcm pcm(quiet,nowUs);
        pcm.configureSampleClock(true);
        pcm.setVideoBuffering(true);
        assert(pcm.openTimedSink() && pcm.write(samples,1024) && pcm.start());
        assert(pcm.requestPause(true));
        uint64_t accepted=0;
        awaitCondition([&]{return pcm.pauseStatus(accepted);});
        assert(accepted==0);
        assert(pcm.requestPause(false));
        if(i%2==0)pcm.setVideoBuffering(false);
        assert(pcm.finish(false));
    }
    puts("PASS: opt7 drain, responsive audio and video waits, simultaneous holds, refill and cancellation");
}
