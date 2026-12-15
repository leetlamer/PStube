#pragma once
#include "live_adaptive.h"
#include "native_worker_attributes.h"
#include <atomic>
#include <memory>

namespace pstube_native {
// A temporary connection failure shares the same two-attempt budget as a normal refresh.
struct LiveTrackInventory {
    LiveAdaptiveVideo track;
    bool matchedLive=false;
    bool transientFailure=false;
    std::string playlistUrl{};
};
class LiveTrackRecheck {
public:
    using Load=LiveTrackInventory (*)(const smarttube::Request&,const std::string&,unsigned,Log,std::atomic<bool>&,CURL*);
private:
    smarttube::Request request;
    std::string id;
    std::shared_ptr<CURL> connection;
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
        self.result=self.load(self.request,self.id,self.limit,self.log,self.cancelled,self.connection.get());
        self.done=true;
        return nullptr;
    }
public:
    LiveTrackRecheck(const smarttube::Request& original,const std::string& videoId,Load fetch,Log trace,std::shared_ptr<CURL> playerConnection={})
        :request(original),id(videoId),connection(std::move(playerConnection)),load(fetch),log(trace){}
    ~LiveTrackRecheck(){
        cancelled=true;
        if(running)pthread_join(worker,nullptr);
    }
    LiveAdaptiveVideo upgrade;
    std::string replacementPlaylist;
    std::string upgradedPlaylistOrigin;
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
            if(!result.matchedLive && !result.transientFailure)disabled=true;
            if(result.transientFailure)
                log("native_live_inventory_recovery next_s=%u attempt=%u",attempts<2?5u:0u,attempts);
            // The presentation clock restarts at zero when a better track opens.
            nextCheckUs=(better?0:watchedUs)+(result.transientFailure?5000000:30000000);
            if(better)upgrade=std::move(track);
            else if(result.matchedLive)replacementPlaylist=std::move(result.playlistUrl);
            return better;
        }
        if(attempts>=2 || watchedUs<nextCheckUs || !playing || playing>ceiling || (playing==ceiling && playingVp9 && fps>=60) || request.url.empty() ||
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
