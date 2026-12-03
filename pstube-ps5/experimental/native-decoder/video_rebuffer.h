#pragma once
namespace pstube_native {
struct VideoRebufferStats {unsigned events=0;uint64_t waitUs=0,maxWaitUs=0;};
template<class Queue,class Audio>
bool waitForVideoBuffer(Queue& queue,Audio& audio,Log log,uint64_t (*clock)(),unsigned refill,VideoRebufferStats& stats,int (*deliveryReady)(void*)=nullptr,void* deliveryContext=nullptr){
    int state=queue.readiness(1);if(state)return state>0;
    uint64_t begin=clock(),until=begin+30000000;bool ok=audio.requestPause(true),ack=false;
    log("video_rebuffer_begin event=%u refill_pictures=%u compressed_reserve_gate=%d",++stats.events,refill,deliveryReady!=nullptr);
    while(ok && clock()<until){uint64_t frames=0;if(!ack)ack=audio.pauseStatus(frames);
        state=queue.readiness(refill);if(state<0){ok=false;break;}if(state>0){int delivery=deliveryReady?deliveryReady(deliveryContext):1;if(delivery<0){ok=false;break;}if(delivery>0)break;state=0;}
        sceKernelUsleep(1000);
    }
    ok=ok && state>0;bool resumed=audio.requestPause(false);uint64_t elapsed=clock()-begin;
    stats.waitUs+=elapsed;if(elapsed>stats.maxWaitUs)stats.maxWaitUs=elapsed;
    log("video_rebuffer_end ok=%d elapsed_us=%llu audio_pause_ack=%d",ok && resumed,(unsigned long long)elapsed,ack);return ok && resumed;
}
}
