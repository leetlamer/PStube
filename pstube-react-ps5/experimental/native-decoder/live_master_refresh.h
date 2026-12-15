#pragma once
#include "../../src/shared/live_hls.h"
#include <atomic>
#include <curl/curl.h>
namespace pstube_native {
// Keep the last working playlist until the next rendition opens. A second
// upgrade lets a broadcast publish 1440p and then 2160p during one viewing.
template<class Play>
bool playLiveUpgrades(const std::string* original,std::string candidate,int& action,Play play){
    const std::string* previous=original;
    std::string previousBody;
    for(unsigned step=0;step<2;++step){
        std::string next;
        bool ok=play(&candidate,step==0?&next:nullptr,false);
        if(!ok && !action)return play(previous,nullptr,true);
        if(!ok || action || next.empty())return ok;
        previousBody=std::move(candidate);
        previous=&previousBody;
        candidate=std::move(next);
    }
    return true;
}
// Select from this source's own master so a failed 2160p rendition can fall
// back to 1440p when available. A user exit ends the sequence immediately.
template<class Play>
bool playLowerLiveHls(const std::string& master,const std::string& origin,unsigned previous,int& action,Play play){
    while(previous>1080 && !action){
        smarttube::LiveHlsVariant variant;
        std::string error;
        unsigned limit=previous>1440?1440:1080;
        if(!smarttube::selectLiveHls(master,origin,limit,60,variant,error,nullptr,"original",true))break;
        unsigned edge=std::min(variant.width,variant.height);
        if(!edge || edge>=previous)break;
        if(play(previous,edge,variant))return true;
        previous=edge;
    }
    return false;
}
// The UI publishes one request at a time. The first idle HLS reader claims it using its own connection.
struct LiveMasterRefresh {
    smarttube::Request request;
    std::string body;
    Log log=nullptr;
    unsigned attempts=0,completedChecks=0,consecutiveFailures=0;
    int64_t nextCheckUs=12000000;
    bool inFlight=false,fetched=false;
    unsigned listedEdge=0;
    unsigned confirmedEdge=0,matchingReplacements=0;
    bool checkingReplacement=false;
    std::atomic<bool> pending{false},finished{false};
    void prioritizeListedQuality(unsigned listed,unsigned playing,unsigned ceiling){
        listedEdge=listed;
        if(!attempts && listed>playing && playing<ceiling)nextCheckUs=2000000;
    }
    // Check the replacement once. The working URL stays available if it fails.
    void scheduleReplacement(const smarttube::Request& working,std::string& replacement,Log trace,int64_t watchedUs){
        if(inFlight || replacement.empty())return;
        if(replacement==working.url){replacement.clear();return;}
        auto candidate=working;
        candidate.url.swap(replacement);
        replacement.clear();
        nextCheckUs=watchedUs;
        schedule(candidate,trace,watchedUs);
        checkingReplacement=true;
        trace("native_live_master_replacement scheduled=1");
    }
    void schedule(const smarttube::Request& master,Log trace,int64_t watchedUs){
        if(inFlight || watchedUs<nextCheckUs)return;
        checkingReplacement=false;
        request=master;request.revalidatePlaylist=true;log=trace;
        ++attempts;
        inFlight=true;
        pending=true;
    }
    void fetchWhileIdle(CURL* connection,std::atomic<bool>& cancelled,uint64_t idleMs,const char* reader="video"){
        if(!connection || cancelled.load() || idleMs<1150 || !pending.exchange(false))return;
        long seconds=idleMs>=2150?2:1;
        body.clear();
        fetched=ytFetch(request,body,log,&cancelled,512*1024,nullptr,nullptr,seconds,nullptr,connection,true);
        if(!fetched)body.clear();
        log("native_live_master_fetch fetched=%d bytes=%zu idle_ms=%llu reader=%s",fetched,body.size(),(unsigned long long)idleMs,reader);
        finished=true;
    }
    bool takeUpgrade(const smarttube::LiveHlsVariant& playing,unsigned ceiling,std::string& upgraded,int64_t watchedUs){
        if(!finished.load() || !finished.exchange(false))return false;
        inFlight=false;
        smarttube::LiveHlsVariant candidate;
        std::string error;
        smarttube::LiveHlsDiagnostics diagnostic;
        bool valid=fetched && smarttube::selectLiveHls(body,request.url,ceiling,60,candidate,error,&diagnostic,"original",true);
        const unsigned current=std::min(playing.width,playing.height);
        unsigned delaySeconds;
        if(valid || diagnostic.variants){
            consecutiveFailures=0;
            ++completedChecks;
            const bool higherListed=current<std::min(listedEdge,ceiling);
            if(!valid || diagnostic.highestListedEdge!=current || current!=confirmedEdge){
                matchingReplacements=0;
                confirmedEdge=current;
            }
            if(checkingReplacement && valid && diagnostic.highestListedEdge==current && matchingReplacements<2)
                ++matchingReplacements;
            delaySeconds=higherListed && matchingReplacements<2?30:completedChecks==1?30:completedChecks==2?60:120;
        }else{
            matchingReplacements=0;
            constexpr unsigned delays[]={5,15,30,60,120};
            delaySeconds=delays[std::min(consecutiveFailures,4u)];
            if(consecutiveFailures<4)++consecutiveFailures;
        }
        nextCheckUs=watchedUs+int64_t(delaySeconds)*1000000;
        bool better=valid && smarttube::preferLiveHlsVariant(candidate,playing);
        log("native_live_master_refresh valid=%d current=%u offered=%u vp9=%d upgrade=%d attempt=%u next_s=%u",valid,
            std::min(playing.width,playing.height),std::min(candidate.width,candidate.height),candidate.vp9,better,attempts,delaySeconds);
        if(fetched)log("native_live_master_ladder listed_edge=%u highest_result=%s variants=%u accepted=%u",
            diagnostic.highestListedEdge,diagnostic.highestListedResult.empty()?"unknown":diagnostic.highestListedResult.c_str(),
            diagnostic.variants,diagnostic.accepted);
        if(better)upgraded=std::move(body);
        return better;
    }
};
}
