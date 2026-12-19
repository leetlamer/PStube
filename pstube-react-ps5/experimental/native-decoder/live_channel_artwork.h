#pragma once
#include "native_icon_cache.h"
#include "native_worker_attributes.h"
#include <atomic>

namespace pstube_native {
inline std::string channelArtworkUrl(std::string url){
    if(!smarttube::channelPhotoUrl(url))return {};
    if(url.find('?')==std::string::npos){
        auto size=url.find('=');
        if(size!=std::string::npos)url.resize(size);
        url+="=s128-c-rj";
    }
    return url;
}

inline bool readChannelArtwork(const std::string& url,std::string& bytes,Log log,std::atomic<bool>* cancel=nullptr){
    bytes.resize(524288);
    auto cached=nativeReadIcon(url,bytes.data(),bytes.size());
    bytes.resize(cached);
    if(cached)return true;
    if(cancel && cancel->load())return false;
    smarttube::Request photo;
    photo.httpGet=true;photo.url=url;photo.accept="image/jpeg";
    if(!ytFetch(photo,bytes,log,cancel,524288,nullptr,nullptr,3))bytes.clear();
    return false;
}

// One cancellable worker services both optional requests in sequence. It owns
// only a public image URL and a video ID. The playback thread publishes results.
class LiveChannelArtwork {
    using Metrics=bool(*)(smarttube::Video&,Log,std::atomic<bool>*);
    std::string url,bytes;
    smarttube::Video ratings;
    Metrics metrics=nullptr;
    Log log;
    pthread_t worker{};
    std::atomic<bool> done{false},cancel{false};
    bool attempted=false,running=false,cached=false;
    static void* load(void* opaque){
        auto& self=*static_cast<LiveChannelArtwork*>(opaque);
        if(!self.url.empty())self.cached=readChannelArtwork(self.url,self.bytes,self.log,&self.cancel);
        if(self.metrics && !self.cancel.load())self.metrics(self.ratings,self.log,&self.cancel);
        self.done=true;
        return nullptr;
    }
public:
    explicit LiveChannelArtwork(Log trace):log(trace){}
    template<class Publish,class Counts>
    void poll(const std::string& source,Publish publish,const std::string& id,Metrics fetch,Counts counts){
        if(running && done.load()){
            pthread_join(worker,nullptr);
            running=false;
            if(!cancel && ratings.id==id){
                if(!bytes.empty() && channelArtworkUrl(source)==url)publish(url,bytes,cached);
                if(metrics)counts(ratings);
            }
            std::string{}.swap(bytes);
        }
        if(attempted)return;
        url=channelArtworkUrl(source);
        if(url.empty() && !fetch)return;
        attempted=true;
        ratings.id=id;
        metrics=fetch;
        auto* attributes=nativeWorkerAttributes.get();
        running=attributes && pthread_create(&worker,attributes,load,this)==0;
        log("native_deferred_details started=%d artwork=%d ratings=%d",running,!url.empty(),metrics!=nullptr);
    }
    template<class Publish> void poll(const std::string& source,Publish publish){
        poll(source,publish,{},nullptr,[](const auto&){});
    }
    void finish(){
        cancel=true;
        if(running)pthread_join(worker,nullptr);
        running=false;attempted=false;cached=false;url.clear();std::string{}.swap(bytes);
        ratings={};metrics=nullptr;done=false;cancel=false;
    }
    ~LiveChannelArtwork(){finish();}
};
}
