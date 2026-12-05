#pragma once
#include "../../src/shared/core.h"
#include "native_transport_retry.h"
#include <algorithm>
namespace pstube_native {
struct LiveAdaptiveVideo {
    std::string url,agent;
    unsigned width=0,height=0,fps=0,seconds=0;
    bool vp9=false;
    unsigned quality()const{return std::min(width,height);}
};
inline void considerLiveAdaptive(LiveAdaptiveVideo& best,const smarttube::PlayerInfo& info,const std::string& agent,unsigned ceiling){
    if(!info.live || info.status!="OK")return;
    for(const auto& s:info.streams){
        bool vp9=s.mime.find("vp9")!=std::string::npos || s.mime.find("vp09.00")!=std::string::npos;
        bool avc=s.mime.find("avc1.")!=std::string::npos;
        if((!vp9 && !avc) || s.bt2020Pq || s.mime.find("vp9.2")!=std::string::npos ||
           !s.adaptive || s.requiresSignature || !nativeGoogleMediaOrigin(s.url) ||
           s.url.find("/videoplayback?")==std::string::npos || s.url.find("&sq=")!=std::string::npos ||
           s.url.find("?sq=")!=std::string::npos || s.url.find('#')!=std::string::npos ||
           s.liveSegmentSeconds<=0 || s.liveSegmentSeconds>30 || s.fps<=0 || s.fps>60 ||
           s.width<2 || s.height<2 || s.width>3840 || s.height>2160 || ((s.width|s.height)&1))continue;
        unsigned edge=unsigned(std::min(s.width,s.height));
        if(edge<=1080 || edge>ceiling || edge<best.quality() || (edge==best.quality() && unsigned(s.fps)<=best.fps))continue;
        best={s.url,agent,unsigned(s.width),unsigned(s.height),unsigned(s.fps),unsigned(s.liveSegmentSeconds),vp9};
    }
}
// The HLS playlist is the clock. Use only explicit YouTube segment numbers from
// its signed media URIs. EXT-X-MEDIA-SEQUENCE can use a different numbering base.
inline bool liveSegmentNumber(const std::string& uri,std::string& value){
    if(!nativeGoogleMediaOrigin(uri))return false;
    for(const char* field:{"/sq/","?sq=","&sq="}){
        auto at=uri.find(field);if(at==std::string::npos)continue;
        at+=4;auto end=uri.find_first_not_of("0123456789",at);
        if(end==std::string::npos)end=uri.size();
        if(end==at || end-at>15 || (end<uri.size() && uri[end]!='/' && uri[end]!='&' && uri[end]!='?'))return false;
        value=uri.substr(at,end-at);return true;
    }
    return false;
}
}
