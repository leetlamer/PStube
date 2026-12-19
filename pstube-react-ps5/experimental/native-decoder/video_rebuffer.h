#pragma once
#include "playback_wait.h"
namespace pstube_native {
struct VideoRebufferStats {
    unsigned events=0,briefWaits=0,deliverySeconds=0;
    uint64_t waitUs=0,maxWaitUs=0,lastResumeUs=0,lastWaitUs=0;
    void begin(uint64_t now){
        bool repeated=lastResumeUs && now-lastResumeUs<30000000 && lastWaitUs>=250000;
        deliverySeconds=repeated?(deliverySeconds?5:3):0;
        ++events;
    }
};
template<class Queue,class Audio>
bool waitForVideoBuffer(Queue& queue,Audio& audio,Log log,uint64_t (*clock)(),unsigned refill,VideoRebufferStats& stats,int (*deliveryReady)(void*)=nullptr,void* deliveryContext=nullptr,unsigned graceUs=0,PlaybackWait* controls=nullptr){
    int state=queue.readiness(1);if(state)return state>0;
    uint64_t begin=clock();
    if(graceUs){
        // Let a nearly finished picture arrive while the audio clock is still running.
        while(clock()-begin<graceUs){
            sceKernelUsleep(250);
            state=queue.readiness(1);
            if(state<0)return false;
            if(state>0){++stats.briefWaits;return true;}
        }
    }
    uint64_t until=begin+30000000,nextPoll=begin+16000;bool ok=audio.requestPause(true),ack=false;
    stats.begin(begin);
    log("video_rebuffer_begin event=%u refill_pictures=%u compressed_reserve_gate=%d recovery_target_seconds=%u",stats.events,refill,deliveryReady!=nullptr,deliveryReady?stats.deliverySeconds:0);
    while(ok && clock()<until){uint64_t frames=0;if(!ack)ack=audio.pauseStatus(frames);
        state=queue.readiness(refill);if(state<0){ok=false;break;}if(state>0){int delivery=deliveryReady?deliveryReady(deliveryContext):1;if(delivery<0){ok=false;break;}if(delivery>0)break;state=0;}
        if(controls && !controls->service(clock,nextPoll,until)){ok=false;break;}
        sceKernelUsleep(1000);
    }
    ok=ok && state>0;bool resumed=audio.requestPause(false);stats.lastResumeUs=clock();uint64_t elapsed=stats.lastResumeUs-begin;stats.lastWaitUs=elapsed;
    stats.waitUs+=elapsed;if(elapsed>stats.maxWaitUs)stats.maxWaitUs=elapsed;
    log("video_rebuffer_end ok=%d elapsed_us=%llu audio_pause_ack=%d",ok && resumed,(unsigned long long)elapsed,ack);return ok && resumed;
}
}
