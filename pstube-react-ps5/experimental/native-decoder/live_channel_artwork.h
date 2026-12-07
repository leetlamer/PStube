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

// Only compressed public artwork crosses threads. The playback owner decodes
// and publishes the image while its controls are visible.
class LiveChannelArtwork {
    std::string url,bytes;
    Log log;
    pthread_t worker{};
    std::atomic<bool> done{false},cancel{false};
    bool running=false,cached=false;
    static void* load(void* opaque){
        auto& self=*static_cast<LiveChannelArtwork*>(opaque);
        self.cached=readChannelArtwork(self.url,self.bytes,self.log,&self.cancel);
        self.done=true;
        return nullptr;
    }
public:
    explicit LiveChannelArtwork(Log trace):log(trace){}
    template<class Publish> void poll(const std::string& source,Publish publish){
        if(running && done.load()){
            pthread_join(worker,nullptr);
            running=false;
            if(!bytes.empty() && channelArtworkUrl(source)==url)publish(url,bytes,cached);
            std::string{}.swap(bytes);
        }
        if(running || !url.empty())return;
        url=channelArtworkUrl(source);
        if(url.empty())return;
        auto* attributes=nativeWorkerAttributes.get();
        running=attributes && pthread_create(&worker,attributes,load,this)==0;
        log("native_live_channel_artwork started=%d controls_visible=1",running);
    }
    void finish(){
        cancel=true;
        if(running)pthread_join(worker,nullptr);
        running=false;url.clear();std::string{}.swap(bytes);
        done=false;cancel=false;
    }
    ~LiveChannelArtwork(){finish();}
};
}
