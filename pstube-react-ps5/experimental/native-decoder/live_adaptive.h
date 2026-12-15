#pragma once
#include "../../src/shared/video_dimensions.h"
#include "../../src/shared/core.h"
#include "native_transport_retry.h"
#include <algorithm>
#include <string_view>
#include "live_sabr.h"
#include "video_formats.h"
namespace pstube_native {
// Higher live resolutions require an explicit numbered video track.
inline unsigned livePlaylistLimit(unsigned ceiling){return std::min(ceiling,1080u);}
struct LiveAdaptiveVideo {
    std::string url,agent;
    unsigned width=0,height=0,fps=0,seconds=0;
    bool vp9=false,hevc=false;
    SabrTrack sabr{};
    std::string dashMedia{},dashInit{};
    unsigned bitrate=0,formatId=0;
    bool highRateNumberedVp9() const {
        return !url.empty() && vp9 && !sabr.itag && dashMedia.empty() && quality()>=2160 && fps>=50;
    }
    size_t startupReserve() const {
        // One second of compressed media, bounded even for unusual stream metadata.
        return std::clamp<size_t>(bitrate?bitrate/8:2u*1024*1024,512u*1024,4u*1024*1024);
    }
    unsigned quality()const{return std::min(width,height);}
};
inline VideoFormat liveFormat(const LiveAdaptiveVideo& track){
    return {track.sabr.itag?VideoDelivery::Server:track.dashMedia.empty()?VideoDelivery::Segments:VideoDelivery::Dash,
        track.width,track.height,track.fps*1000,track.bitrate?track.bitrate:unsigned(std::max(0,int(track.sabr.bitrate))),
        track.sabr.itag?unsigned(track.sabr.itag):track.formatId,track.vp9?"VP9":track.hevc?"HEVC":"AVC"};
}
inline void rememberLiveTrack(std::vector<LiveAdaptiveVideo>* tracks,const LiveAdaptiveVideo& track){
    if(!tracks || track.url.empty() || tracks->size()>=64)return;
    const auto format=liveFormat(track);
    if(std::none_of(tracks->begin(),tracks->end(),[&](const auto& item){return liveFormat(item)==format;}))
        tracks->push_back(track);
}
// URL-less format listings only describe a potential adaptive stream. Continue
// comparing playlist and direct renditions until one reaches the selected limit.
inline bool liveHasTargetRoute(unsigned playlistEdge,const LiveAdaptiveVideo& direct,unsigned ceiling){
    return playlistEdge>=ceiling || (!direct.url.empty() && !direct.sabr.itag && direct.quality()>=ceiling);
}
inline bool preferLiveVideo(const LiveAdaptiveVideo& offer,unsigned playlistEdge,unsigned playlistFps,
                            bool playlistVp9,unsigned ceiling){
    if(offer.url.empty() || offer.quality()>ceiling)return false;
    if(offer.quality()!=playlistEdge)return offer.quality()>playlistEdge;
    // At equal quality keep the playlist if the alternate still needs a media grant.
    if(offer.sabr.itag || (playlistVp9 && !offer.vp9))return false;
    return offer.fps>playlistFps || (offer.fps==playlistFps && offer.vp9 && !playlistVp9);
}
inline std::string liveSequenceUrl(const std::string& url,const std::string& sequence){
    if(!nativeGoogleMediaOrigin(url) || sequence.empty() || sequence.size()>15 ||
       sequence.find_first_not_of("0123456789")!=std::string::npos ||
       url.find_first_of("#\r\n\\")!=std::string::npos)return {};
    size_t path=url.find('/',8),query=url.find('?',path);
    if(url.find("&sq=")!=std::string::npos || url.find("?sq=")!=std::string::npos ||
       url.find("/sq/",path)!=std::string::npos)return {};
    if(url.compare(path,15,"/videoplayback?")==0)return url+"&sq="+sequence;
    if(url.compare(path,15,"/videoplayback/")!=0)return {};
    auto base=url.substr(0,query);
    if(base.back()!='/')base+='/';
    return base+"sq/"+sequence+(query==std::string::npos?"":url.substr(query));
}
inline bool liveUrlMarker(const std::string& url){
    for(const char* marker:{"?live=1","&live=1","?source=yt_live_broadcast","&source=yt_live_broadcast"}){
        size_t pos=url.find(marker);
        if(pos!=std::string::npos){size_t end=pos+std::char_traits<char>::length(marker);if(end==url.size() || url[end]=='&')return true;}
    }
    return url.find("/live/1/")!=std::string::npos || url.find("/source/yt_live_broadcast/")!=std::string::npos;
}
inline void retainDirectTrack(LiveAdaptiveVideo& best,LiveAdaptiveVideo* intermediate,const LiveAdaptiveVideo& track){
    auto prefer=[&](const LiveAdaptiveVideo& other){
        if(track.quality()!=other.quality())return track.quality()>other.quality();
        if(track.fps!=other.fps)return track.fps>other.fps;
        return track.vp9 && !other.vp9;
    };
    if(prefer(best))best=track;
    if(intermediate && track.quality()>1080 && track.quality()<=1440 && prefer(*intermediate))*intermediate=track;
}
inline void considerLiveAdaptive(LiveAdaptiveVideo& best,const smarttube::PlayerInfo& info,const std::string& agent,unsigned ceiling,LiveAdaptiveVideo* intermediate=nullptr,std::vector<LiveAdaptiveVideo>* tracks=nullptr){
    if(!info.live || info.status!="OK")return;
    for(const auto& s:info.streams){
        bool vp9=s.mime.find("vp9")!=std::string::npos || s.mime.find("vp09.00")!=std::string::npos;
        bool avc=s.mime.find("avc1.")!=std::string::npos;
        bool hevc=s.mime.find("hvc1.1.")!=std::string::npos || s.mime.find("hev1.1.")!=std::string::npos ||
                  s.mime.find("hvc1.2.")!=std::string::npos || s.mime.find("hev1.2.")!=std::string::npos;
        bool liveUrl=liveUrlMarker(s.url);
        if((!vp9 && !avc && !hevc) || s.bt2020Pq || s.mime.find("vp9.2")!=std::string::npos ||
           !s.adaptive || !s.cipher.empty() || (s.requiresSignature && s.url.find("&n=")==std::string::npos && s.url.find("?n=")==std::string::npos) || liveSequenceUrl(s.url,"0").empty() ||
           s.liveSegmentSeconds<0 || (!s.liveSegmentSeconds && !s.hasDvrWindow && !liveUrl) || s.liveSegmentSeconds>30 || s.fps<=0 || s.fps>60 ||
           !smarttube::fitsUhd420(s.width,s.height))continue;
        unsigned edge=unsigned(std::min(s.width,s.height));
        if(edge>ceiling)continue;
        LiveAdaptiveVideo track{s.url,agent,unsigned(s.width),unsigned(s.height),unsigned(s.fps),unsigned(s.liveSegmentSeconds),vp9,hevc};
        track.bitrate=unsigned(std::max(0,s.bitrate));
        track.formatId=unsigned(std::max(0,s.itag));
        rememberLiveTrack(tracks,track);
        if(edge>=720 && (edge>1080 || vp9))retainDirectTrack(best,intermediate,track);
    }
}
inline void chooseSabrPair(LiveAdaptiveVideo& best,const smarttube::PlayerInfo& info,
                           const smarttube::Request& request,unsigned ceiling,bool onDemand){
    if(info.live==onDemand || info.status!="OK" || !nativeGoogleMediaOrigin(info.sabr) || info.videoId.empty() ||
       request.clientNumber.empty() || request.clientVersion.empty())return;
    auto config=sabrConfigBytes(info.sabrConfig);
    if(config.empty())return;
    const smarttube::Stream* audio=nullptr;
    for(const auto& stream:info.streams){
        if(!stream.adaptive || stream.itag<=0 || stream.mime.rfind("audio/",0) || stream.autoDubbed)continue;
        if(onDemand && !((stream.mime.rfind("audio/mp4",0)==0 && stream.mime.find("mp4a")!=stream.mime.npos) ||
                         (stream.mime.rfind("audio/webm",0)==0 && stream.mime.find("opus")!=stream.mime.npos)))continue;
        auto isStandardAac=[](const smarttube::Stream& s){
            return s.itag==140 && s.mime.rfind("audio/mp4",0)==0 && s.mime.find("mp4a.40.2")!=std::string::npos;
        };
        if(!audio || stream.audioDefault!=audio->audioDefault){
            if(!audio || stream.audioDefault)audio=&stream;
        }else if(isStandardAac(stream)!=isStandardAac(*audio)){
            if(isStandardAac(stream))audio=&stream;
        }else if(stream.bitrate>0 && (audio->bitrate<=0 || stream.bitrate<audio->bitrate)){
            audio=&stream;
        }
    }
    if(!audio)return;
    for(const auto& stream:info.streams){
        if(!stream.adaptive || stream.itag<=0 ||
           (stream.mime.rfind("video/webm",0) && stream.mime.rfind("video/mp4",0)) ||
           (stream.mime.find("vp09.00")==std::string::npos && stream.mime.find("\"vp9\"")==std::string::npos) ||
           stream.bt2020Pq || stream.fps<1 || stream.fps>60 || !smarttube::fitsUhd420(stream.width,stream.height))continue;
        const unsigned edge=unsigned(std::min(stream.width,stream.height));
        if(edge<(onDemand?144u:1080u) || edge>ceiling || edge<best.quality())continue;
        if(edge==best.quality() && (best.sabr.itag==0 || unsigned(stream.fps)<=best.fps))continue;
        SabrTrack track;
        track.config=config;track.videoId=info.videoId;track.client=unsigned(atoi(request.clientNumber.c_str()));
        track.version=request.clientVersion;track.video=sabrFormat(stream.itag,stream.lastModified,stream.xtags);
        track.audioItag=unsigned(audio->itag);
        track.audio=sabrFormat(audio->itag,audio->lastModified,audio->xtags);
        if(audio->bitrate>0)track.audioBitrate=unsigned(audio->bitrate);
        track.itag=stream.itag;track.bitrate=std::max(1,stream.bitrate);track.height=stream.height;
        best={info.sabr,request.userAgent,unsigned(stream.width),unsigned(stream.height),unsigned(stream.fps),
              unsigned(std::clamp(stream.liveSegmentSeconds,0,30)),true,false,std::move(track)};
    }
}
inline void considerLiveSabr(LiveAdaptiveVideo& best,const smarttube::PlayerInfo& info,
                             const smarttube::Request& request,unsigned ceiling){
    chooseSabrPair(best,info,request,ceiling,false);
}
inline bool signedLivePair(const smarttube::PlayerInfo& info,const LiveAdaptiveVideo& track,
                           const std::string& videoId,bool authenticated){
    return authenticated && info.status=="OK" && info.live && info.videoId==videoId && info.hls.empty() &&
        track.sabr.videoId==videoId && track.sabr.audioItag && track.sabr.itag && !track.url.empty();
}
inline void considerLiveRoutes(LiveAdaptiveVideo& best,LiveAdaptiveVideo& direct,
                               const smarttube::PlayerInfo& info,const smarttube::Request& request,unsigned ceiling,LiveAdaptiveVideo* intermediate=nullptr,std::vector<LiveAdaptiveVideo>* tracks=nullptr){
    considerLiveAdaptive(direct,info,request.userAgent,ceiling,intermediate,tracks);
    best=direct;
}
// The HLS playlist is the clock. Use only explicit YouTube segment numbers from
// its signed media URIs. EXT-X-MEDIA-SEQUENCE can use a different numbering base.
// A segment's response can also identify its own sequence. The live head
// is a different point in time and must never be used as that segment's ID.
struct LiveSegmentHeader {
    std::string number;
    bool invalid=false;
    static size_t read(char* bytes,size_t size,size_t count,void* opaque){
        if(size && count>SIZE_MAX/size)return 0;
        const size_t length=size*count;
        std::string_view line(bytes,length);
        auto& header=*static_cast<LiveSegmentHeader*>(opaque);
        if(line.substr(0,5)=="HTTP/"){header.number.clear();header.invalid=false;return length;}
        constexpr std::string_view name="x-sequence-num:";
        if(line.size()<name.size())return length;
        for(size_t i=0;i<name.size();++i){
            char c=line[i];
            if(c>='A' && c<='Z')c=char(c-'A'+'a');
            if(c!=name[i])return length;
        }
        line.remove_prefix(name.size());
        auto first=line.find_first_not_of(" \t"),last=line.find_last_not_of(" \t\r\n");
        if(first==line.npos || last==line.npos || last<first){header.invalid=true;return length;}
        const auto value=line.substr(first,last-first+1);
        if(value.size()>15 || value.find_first_not_of("0123456789")!=value.npos ||
           (!header.number.empty() && value!=header.number))header.invalid=true;
        else header.number=value;
        return length;
    }
};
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
