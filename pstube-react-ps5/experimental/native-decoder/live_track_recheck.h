#pragma once
#include "live_adaptive.h"
#include "native_worker_attributes.h"
#include <atomic>

namespace pstube_native {
// Only a successful inventory for this broadcast can schedule a second check.
struct LiveTrackInventory {
    LiveAdaptiveVideo track;
    bool matchedLive=false;
};
class LiveTrackRecheck {
public:
    using Load=LiveTrackInventory (*)(const smarttube::Request&,const std::string&,unsigned,Log,std::atomic<bool>&);
private:
    smarttube::Request request;
    std::string id;
    Load load;
    Log log;
    unsigned limit=0;
    pthread_t worker{};
    std::atomic<bool> cancelled{false},done{false};
    unsigned attempts=0;
    int64_t nextCheckUs=3000000;
    bool running=false,disabled=false;
    LiveTrackInventory result;

    static void* run(void* context){
        auto& self=*static_cast<LiveTrackRecheck*>(context);
        self.result=self.load(self.request,self.id,self.limit,self.log,self.cancelled);
        self.done=true;
        return nullptr;
    }
public:
    LiveTrackRecheck(const smarttube::Request& original,const std::string& videoId,Load fetch,Log trace)
        :request(original),id(videoId),load(fetch),log(trace){}
    ~LiveTrackRecheck(){
        cancelled=true;
        if(running)pthread_join(worker,nullptr);
    }
    LiveAdaptiveVideo upgrade;
    void stopChecking(){disabled=true;cancelled=true;}
    bool poll(unsigned playing,unsigned fps,bool playingVp9,unsigned ceiling,int64_t watchedUs){
        if(disabled)return false;
        if(running){
            if(!done.load())return false;
            pthread_join(worker,nullptr);
            running=false;
            auto& track=result.track;
            bool better=result.matchedLive && !track.sabr.itag && preferLiveVideo(track,playing,fps,playingVp9,ceiling);
            log("native_live_track_recheck current=%u available=%u current_vp9=%d available_vp9=%d upgrade=%d attempt=%u matched=%d",
                playing,track.quality(),playingVp9,track.vp9,better,attempts,result.matchedLive);
            if(!result.matchedLive)disabled=true;
            // The presentation clock restarts at zero when a better track opens.
            nextCheckUs=(better?0:watchedUs)+30000000;
            if(better)upgrade=std::move(track);
            return better;
        }
        if(attempts>=2 || watchedUs<nextCheckUs || !playing || playing>ceiling || (playing==ceiling && playingVp9) || request.url.empty() ||
           !request.authorization.empty())return false;
        ++attempts;
        done=false;
        limit=ceiling;
        auto* attributes=nativeWorkerAttributes.get();
        running=attributes && pthread_create(&worker,attributes,run,this)==0;
        if(!running)disabled=true;
        log("native_live_track_recheck started=%d current=%u ceiling=%u attempt=%u",running,playing,ceiling,attempts);
        return false;
    }
};
}
