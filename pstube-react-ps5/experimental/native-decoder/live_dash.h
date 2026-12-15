#pragma once
#include "live_adaptive.h"
#include <expat.h>
#include <string_view>

namespace pstube_native {
inline bool safeDashUrl(const std::string& url){
    return url.size()<=16384 && url.find_first_of(" \t\r\n\\#")==url.npos &&
           (nativeGoogleMediaOrigin(url) || url.rfind("https://manifest.youtube.com/",0)==0);
}
inline std::string resolveDashUrl(const std::string& base,const std::string& ref){
    if(ref.empty())return base;
    if(safeDashUrl(ref))return ref;
    if(!safeDashUrl(base) || ref.find(':')!=ref.npos || ref.find("..")!=ref.npos ||
       ref.rfind("//",0)==0)return {};
    std::string result;
    if(ref.front()=='&' && base.find('?')!=base.npos)result=base+ref;
    else if(ref.front()=='?')result=base.substr(0,base.find('?'))+ref;
    else if(ref.front()=='/')result=base.substr(0,base.find('/',8))+ref;
    else{
        auto path=base.substr(0,base.find('?'));
        result=path.substr(0,path.rfind('/')+1)+ref;
    }
    return safeDashUrl(result)?result:std::string{};
}
// The auxiliary video reader shares the HLS audio clock. Only an explicit
// YouTube sq variable can be indexed by the service sequence in the HLS URI.
inline std::string dashNumberedUrl(std::string media,const std::string& number){
    if(number.empty() || number.size()>15 || number.find_first_not_of("0123456789")!=number.npos)return {};
    const std::string token="$Number$";
    auto pos=media.find(token);
    if(pos<3 || pos==media.npos || media.find('$',pos+token.size())!=media.npos || media.find('$')!=pos)return {};
    bool query=pos>=4 && (media.compare(pos-4,4,"?sq=")==0 || media.compare(pos-4,4,"&sq=")==0);
    bool path=pos>=4 && media.compare(pos-4,4,"/sq/")==0;
    auto end=pos+token.size();
    if((!query && !path) || (end<media.size() && media[end]!='/' && media[end]!='?' && media[end]!='&'))return {};
    media.replace(pos,token.size(),number);
    return nativeGoogleMediaOrigin(media) && safeDashUrl(media)?media:std::string{};
}
class LiveDashManifest {
    struct Scope {
        int parent=-1;
        std::string type,base,media,init,id,codec,mime,width,height,fps,duration,timescale,bandwidth;
        bool excluded=false;
    };
    enum Element{Other,Container,Base,Template};
    struct Frame{Element kind;int owner;};
    XML_Parser parser=nullptr;
    std::vector<Scope> scopes;
    std::vector<Frame> stack;
    bool dynamic=false;
    unsigned periods=0;
    static std::string attribute(const char** attrs,const char* key){
        for(;*attrs;attrs+=2)if(strcmp(attrs[0],key)==0)return attrs[1];
        return {};
    }
    static void XMLCALL start(void* opaque,const char* name,const char** attrs){
        auto& self=*static_cast<LiveDashManifest*>(opaque);
        if(self.stack.size()>=32 || self.scopes.size()>=256){XML_StopParser(self.parser,XML_FALSE);return;}
        std::string_view tag(name);
        constexpr std::string_view ns="urn:mpeg:dash:schema:mpd:2011|";
        if(tag.substr(0,ns.size())==ns)tag.remove_prefix(ns.size());
        auto parent=self.stack.empty()?Frame{Other,-1}:self.stack.back();
        Frame next{Other,-1};
        auto parentType=parent.kind==Container?self.scopes[parent.owner].type:std::string{};
        if((tag=="MPD" && self.stack.empty()) || (tag=="Period" && parentType=="MPD") ||
           (tag=="AdaptationSet" && parentType=="Period") || (tag=="Representation" && parentType=="AdaptationSet")){
            if(tag=="MPD")self.dynamic=attribute(attrs,"type")=="dynamic";
            if(tag=="Period")++self.periods;
            Scope s;s.parent=parent.owner;s.type=std::string(tag);
            s.id=attribute(attrs,"id");s.codec=attribute(attrs,"codecs");s.mime=attribute(attrs,"mimeType");
            s.bandwidth=attribute(attrs,"bandwidth");s.width=attribute(attrs,"width");s.height=attribute(attrs,"height");s.fps=attribute(attrs,"frameRate");
            next={Container,int(self.scopes.size())};self.scopes.push_back(std::move(s));
        }else if(parent.kind==Container){
            auto& s=self.scopes[parent.owner];
            if(tag=="BaseURL" && s.base.empty())next={Base,parent.owner};
            if(tag=="SegmentTemplate"){
                s.media=attribute(attrs,"media");s.init=attribute(attrs,"initialization");
                s.duration=attribute(attrs,"duration");s.timescale=attribute(attrs,"timescale");next={Template,parent.owner};
            }
            if((tag=="EssentialProperty" || tag=="SupplementalProperty") &&
               attribute(attrs,"schemeIdUri")=="urn:mpeg:mpegB:cicp:TransferCharacteristics"){
                auto transfer=attribute(attrs,"value");if(transfer=="16" || transfer=="18")s.excluded=true;
            }
            if(tag=="ContentProtection" || tag=="SegmentList" || tag=="SegmentBase")s.excluded=true;
        }else if(parent.kind==Template && tag=="Initialization"){
            auto& s=self.scopes[parent.owner];
            s.init=attribute(attrs,"sourceURL");
            if(!attribute(attrs,"range").empty() || s.init.empty())s.excluded=true;
        }
        self.stack.push_back(next);
    }
    static void XMLCALL end(void* opaque,const char*){
        static_cast<LiveDashManifest*>(opaque)->stack.pop_back();
    }
    static void XMLCALL chars(void* opaque,const char* text,int len){
        auto& self=*static_cast<LiveDashManifest*>(opaque);
        if(self.stack.empty() || self.stack.back().kind!=Base)return;
        auto& base=self.scopes[self.stack.back().owner].base;
        if(base.size()+size_t(len)>16384){XML_StopParser(self.parser,XML_FALSE);return;}
        base.append(text,size_t(len));
    }
    static void XMLCALL doctype(void* opaque,const char*,const char*,const char*,int){
        XML_StopParser(static_cast<LiveDashManifest*>(opaque)->parser,XML_FALSE);
    }
    static unsigned integer(const std::string& text){
        if(text.empty() || text.size()>9 || text.find_first_not_of("0123456789")!=text.npos)return 0;
        return unsigned(strtoul(text.c_str(),nullptr,10));
    }
    static unsigned frameRate(const std::string& text){
        auto slash=text.find('/');
        unsigned n=integer(text.substr(0,slash)),d=slash==text.npos?1:integer(text.substr(slash+1));
        return d?(n+d-1)/d:0;
    }
    static std::string expandId(std::string value,const std::string& id){
        constexpr std::string_view key="$RepresentationID$";
        auto p=value.find(key);
        if(p!=value.npos){
            if(id.empty() || id.size()>64 || id.find_first_not_of("0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz._-")!=id.npos)return {};
            value.replace(p,key.size(),id);
        }
        return value;
    }
public:
    static constexpr size_t Limit=1024*1024;
    bool select(const std::string& xml,const std::string& origin,const std::string& agent,unsigned ceiling,LiveAdaptiveVideo& best,LiveAdaptiveVideo* intermediate=nullptr,std::vector<LiveAdaptiveVideo>* tracks=nullptr){
        if(xml.empty() || xml.size()>Limit || !safeDashUrl(origin))return false;
        scopes.clear();stack.clear();dynamic=false;periods=0;
        parser=XML_ParserCreateNS(nullptr,'|');if(!parser)return false;
        XML_SetUserData(parser,this);XML_SetElementHandler(parser,start,end);XML_SetCharacterDataHandler(parser,chars);
        XML_SetStartDoctypeDeclHandler(parser,doctype);
        bool parsed=XML_Parse(parser,xml.data(),int(xml.size()),XML_TRUE)==XML_STATUS_OK;
        XML_ParserFree(parser);parser=nullptr;
        if(!parsed || !dynamic || periods!=1)return false;
        for(const auto& rep:scopes){
            if(rep.type!="Representation")continue;
            std::vector<const Scope*> chain;
            for(auto* p=&rep;p;p=p->parent<0?nullptr:&scopes[p->parent])chain.push_back(p);
            Scope spec;std::string base=origin;
            for(auto it=chain.rbegin();it!=chain.rend();++it){
                const auto& s=**it;spec.excluded|=s.excluded;
                if(!s.base.empty()){
                    auto first=s.base.find_first_not_of(" \r\n\t"),last=s.base.find_last_not_of(" \r\n\t");
                    if(first!=s.base.npos)base=resolveDashUrl(base,s.base.substr(first,last-first+1));
                }
                for(auto field:{&Scope::media,&Scope::init,&Scope::codec,&Scope::mime,&Scope::width,&Scope::height,&Scope::fps,&Scope::duration,&Scope::timescale,&Scope::bandwidth})
                    if(!(s.*field).empty())spec.*field=s.*field;
            }
            auto w=integer(spec.width),h=integer(spec.height),fps=frameRate(spec.fps),edge=std::min(w,h);
            bool vp9=spec.codec=="vp9" || spec.codec.rfind("vp09.00.",0)==0;
            bool hevc=spec.codec.rfind("hvc1.1.",0)==0 || spec.codec.rfind("hev1.1.",0)==0;
            bool avc=spec.codec.rfind("avc1.",0)==0;
            bool supported=(spec.mime=="video/webm" && vp9) || (spec.mime=="video/mp4" && (vp9 || avc || hevc));
            if(spec.excluded || !supported ||
               edge>ceiling ||
               !smarttube::fitsUhd420(w,h) || !fps || fps>60 || spec.media.empty())continue;
            auto media=resolveDashUrl(base,expandId(spec.media,rep.id));
            if(dashNumberedUrl(media,"0").empty())continue;
            std::string init;
            if(!spec.init.empty()){
                auto ref=expandId(spec.init,rep.id);if(ref.empty())continue;
                init=resolveDashUrl(base,ref);
                if(!safeDashUrl(init) || !nativeGoogleMediaOrigin(init) || init.find('$')!=init.npos)continue;
            }
            unsigned scale=spec.timescale.empty()?1:integer(spec.timescale),duration=integer(spec.duration);
            if(!scale || (duration && (uint64_t(duration)>uint64_t(scale)*30)))continue;
            LiveAdaptiveVideo track{media,agent,w,h,fps,(duration+scale/2)/scale,vp9,hevc};
            track.bitrate=integer(spec.bandwidth);
            track.formatId=integer(rep.id);
            track.dashMedia=std::move(media);track.dashInit=std::move(init);
            rememberLiveTrack(tracks,track);
            if(edge>1080 || (edge==1080 && vp9))retainDirectTrack(best,intermediate,track);
        }
        return true;
    }
};

// A refreshed live player response may move its UHD tracks into a DASH manifest.
// Only inspect the document supplied for the broadcast currently on screen.
template<class Fetch>
bool refreshDirectLiveVideo(const smarttube::PlayerInfo& info,const std::string& id,const std::string& agent,
                            unsigned ceiling,LiveAdaptiveVideo& track,Fetch fetch){
    if(!info.live || info.status!="OK" || info.videoId!=id)return false;
    considerLiveAdaptive(track,info,agent,ceiling);
    const bool atTarget=track.quality()>=ceiling && track.vp9 && track.fps>=60;
    if(!atTarget && safeDashUrl(info.dash)){
        std::string document;
        if(fetch(info.dash,document)){
            LiveDashManifest manifest;
            manifest.select(document,info.dash,agent,ceiling,track);
        }
    }
    return true;
}
}
