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
    parser.readPageVisitor=session && pageVisitor;
    std::string unused;
    if(!ytFetch(request,unused,log,cancel,8u*1024*1024,HistoryTvConfig::write,&parser,4,session))return {};
    if(pageLoaded)*pageLoaded=true;
    if(pageVisitor)*pageVisitor=std::move(parser.pageVisitor);
    parser.readPageVisitor=false;
    TvPlayerConfig result{parser.version,parser.timestamp,parser.script};
    if(!result.timestamp && !result.script.empty() && previous && result.script==previous->script &&
       !result.version.empty() && result.version==previous->version && previous->timestamp){
        result.timestamp=previous->timestamp;
        log("youtube_tv_config reused_script=1");
    }
    if(!result.timestamp && !parser.script.empty() && !(cancel && cancel->load())){
        request.url="https://www.youtube.com"+parser.script;
        request.accept="*/*";
        parser.tail.clear();
        parser.received=0;
        if(ytFetch(request,unused,log,cancel,8u*1024*1024,HistoryTvConfig::write,&parser,5))
            result.timestamp=parser.timestamp;
    }
    return result;
}

// Owned by the single playback resolver. The history worker has its own state.
struct TvConfigCache {
    TvPlayerConfig config;
    time_t nextRefresh=0;
    bool refresh(time_t now,Log log,CURLSH* reloadSession=nullptr,std::string* pageVisitor=nullptr){
        if(pageVisitor)pageVisitor->clear();
        if(!reloadSession && now<nextRefresh)return false;
        bool pageLoaded=false;
        auto updated=fetchTvPlayerConfig(log,nullptr,reloadSession,&pageLoaded,pageVisitor,&config);
        bool changed=false;
        if(!updated.version.empty() || updated.timestamp){
            changed=updated.version!=config.version || updated.timestamp!=config.timestamp;
            config=std::move(updated);
        }
        nextRefresh=now+(config.timestamp && !config.version.empty()?300:30);
        log("youtube_tv_config version_present=%d timestamp_present=%d changed=%d",
            !config.version.empty(),config.timestamp!=0,changed);
        return changed || (reloadSession && pageLoaded);
    }
};

inline bool requiresViewerAction(const std::string& status){
    return status=="LOGIN_REQUIRED" || status=="SIGN_IN_REQUIRED" ||
           status=="AGE_CHECK_REQUIRED" || status=="CONTENT_CHECK_REQUIRED";
}

}
