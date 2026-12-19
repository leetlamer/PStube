#pragma once
#include "history_tv_config.h"
#include <ctime>
#include <curl/curl.h>
#include <atomic>
#include <utility>
#include "../../src/shared/tv_oauth.h"

namespace pstube_native {
// Only the synchronous TV requests for this video share cookies. Media workers
// and other clients never receive this handle.
struct PlaybackTvSession {
    CURLSH* handle=nullptr;
    explicit PlaybackTvSession(bool signedIn){
        if(!signedIn)return;
        handle=curl_share_init();
        if(handle && curl_share_setopt(handle,CURLSHOPT_SHARE,CURL_LOCK_DATA_COOKIE)!=CURLSHE_OK){
            curl_share_cleanup(handle);handle=nullptr;
        }
    }
    ~PlaybackTvSession(){if(handle)curl_share_cleanup(handle);}
    PlaybackTvSession(const PlaybackTvSession&)=delete;
    PlaybackTvSession& operator=(const PlaybackTvSession&)=delete;
};

struct TvPlayerConfig {
    std::string version;
    unsigned timestamp=0;
    std::string script{};
};

inline TvPlayerConfig fetchTvPlayerConfig(Log log,std::atomic<bool>* cancel,CURLSH* session=nullptr,bool* pageLoaded=nullptr,std::string* pageVisitor=nullptr,const TvPlayerConfig* previous=nullptr) {
    if(pageLoaded)*pageLoaded=false;
    if(pageVisitor)pageVisitor->clear();
    smarttube::Request request;
    request.httpGet=true;
    request.url="https://www.youtube.com/tv";
    request.userAgent=smarttube::tvUserAgent(0);
    request.accept="text/html";
    HistoryTvConfig parser;
    parser.readPageVisitor=pageVisitor!=nullptr;
    std::string unused;
    if(!ytFetch(request,unused,log,cancel,8u*1024*1024,HistoryTvConfig::write,&parser,4,session))return {};
    if(pageLoaded)*pageLoaded=true;
    if(pageVisitor)*pageVisitor=std::move(parser.pageVisitor);
    parser.readPageVisitor=false;
    TvPlayerConfig result{parser.version,parser.timestamp,parser.script};
    // The configured script identifies the active player. Its timestamp can differ from the page default.
    if(parser.configuredScript)result.timestamp=0;
    else result.script.clear();
    if(!result.timestamp && result.script.empty() && !(cancel && cancel->load())){
        request.url="https://www.youtube.com/tv_config?action_get_config=true&client=lb4&theme=cl";
        request.accept="application/json";
        parser={};
        parser.livingRoomOnly=true;
        if(ytFetch(request,unused,log,cancel,8u*1024*1024,HistoryTvConfig::write,&parser,4) && parser.configuredScript)
            result.script=parser.script;
    }
    if(result.version.empty() && (!result.script.empty() || result.timestamp))
        result.version=smarttube::serviceRequest("browse",{}).clientVersion;
    if(!result.timestamp && !result.script.empty() && previous && result.script==previous->script &&
       !result.version.empty() && result.version==previous->version && previous->timestamp){
        result.timestamp=previous->timestamp;
        log("youtube_tv_config reused_script=1");
    }
    if(!result.timestamp && !result.script.empty() && !(cancel && cancel->load())){
        request.url="https://www.youtube.com"+parser.script;
        request.accept="*/*";
        parser={};
        if(ytFetch(request,unused,log,cancel,8u*1024*1024,HistoryTvConfig::write,&parser,5))
            result.timestamp=parser.timestamp;
    }
    return result;
}

// Owned by the single playback resolver. The history worker has its own state.
struct TvConfigCache {
    TvPlayerConfig config;
    time_t nextRefresh=0;
    bool refresh(time_t now,Log log,CURLSH* reloadSession=nullptr,std::string* pageVisitor=nullptr,std::atomic<bool>* cancel=nullptr){
        if(pageVisitor)pageVisitor->clear();
        if(!reloadSession && now<nextRefresh)return false;
        bool pageLoaded=false;
        auto updated=fetchTvPlayerConfig(log,cancel,reloadSession,&pageLoaded,pageVisitor,&config);
        const bool complete=!updated.version.empty() && updated.timestamp;
        const bool changed=complete && (updated.version!=config.version || updated.timestamp!=config.timestamp ||
                                         updated.script!=config.script);
        if(complete)config=std::move(updated);
        nextRefresh=now+(complete?300:30);
        log("smarttube_config page=%d complete=%d changed=%d",pageLoaded,complete,changed);
        return changed || (reloadSession && pageLoaded);
    }
};

inline bool requiresViewerAction(const std::string& status){
    return smarttube::viewerCheckFor(status,{})!=smarttube::ViewerCheck::None;
}

}
