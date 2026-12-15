#pragma once
#include "../../src/shared/json.h"
#include "live_adaptive.h"
#include <algorithm>
#include <cstring>
#include <cctype>
namespace pstube_native {
// Keep individual playable formats/metadata, never the entire player/ad document.
class PlayerResponseStream {
    bool quoted=false,escaped=false,capturing=false,discard=false,stringValue=false,sawRoot=false,bad=false;
    bool adaptiveArray=false,wrapped=false;unsigned playerDepth=0;
    unsigned depth=0,captureBase=0,formatsDepth=0,streamingDepth=0,expect=0,tokenLength=0;char token[64]{};
    std::string pending,active,object;smarttube::Json data,formats,adaptiveFormats;
    static void set(smarttube::Json& node,const std::string& key,smarttube::Json value){for(size_t i=0;i<node.keys.size();++i)if(node.keys[i]==key){node.children[i]=std::move(value);return;}node.type=smarttube::Json::Object;node.keys.push_back(key);node.children.push_back(std::move(value));}
    static int reportedLogin(const smarttube::Json& context){
        const auto* services=context.get("serviceTrackingParams");
        int result=-1;
        if(!services)return result;
        for(const auto& entry:services->children){
            auto service=entry.string("service");
            if(service!="GFEEDBACK" && service!="GUIDED_HELP")continue;
            const auto* params=entry.get("params");
            if(!params)continue;
            for(const auto& param:params->children){
                if(param.string("key")!="logged_in")continue;
                auto value=param.string("value");
                if(value!="1" && value!="0")continue;
                int current=value=="1"?1:0;
                if(result>=0 && result!=current)return -1;
                result=current;
            }
        }
        return result;
    }
    static const char* selected(const char* key){for(const char* item:{"playerResponse","playbackTracking","responseContext","playabilityStatus","videoDetails","playerMicroformatRenderer","playerStoryboardSpecRenderer","playerCaptionsTracklistRenderer","hlsManifestUrl","dashManifestUrl","serverAbrStreamingUrl","mediaUstreamerRequestConfig","streamingData","adaptiveFormats","formats"})if(!strcmp(key,item))return item;return "";}
    void completed(){if(discard){++oversized;return;}smarttube::Json value;std::string error;if(!smarttube::parseJson(object,value,error)){bad=true;return;}
        if(active=="format"){auto mime=value.string("mimeType");offeredVideoEdge=std::max(offeredVideoEdge,std::min(value.integer("width"),value.integer("height")));
            unsigned width=value.integer("width"),height=value.integer("height");
            if(std::min(width,height)>1080 && smarttube::fitsUhd420(width,height) && mime.rfind("video/",0)==0){
                std::string codec="Video";
                for(const auto& [marker,name]:{std::pair{"vp9","VP9"},{"vp09","VP9"},{"av01","AV1"},{"avc1","AVC"},{"hvc1","HEVC"},{"hev1","HEVC"}})
                    if(mime.find(marker)!=std::string::npos){codec=name;break;}
                listedFormats.addListing({VideoDelivery::Listed,width,height,unsigned(std::clamp(value.integer("fps"),0,240))*1000,
                    0,unsigned(std::max(0,value.integer("itag"))),codec});
            }
            if(formats.children.size()+adaptiveFormats.children.size()>=96)return;
            const auto url=value.string("url");
            bool segments=value.integer("targetDurationSec")>0 || !value.string("targetDurationSec").empty() || smarttube::hasLiveDvrWindow(value) || liveUrlMarker(url);
            if(std::min(value.integer("width"),value.integer("height"))>1080 && highOffers.size()<12){
                std::string codec=mime.substr(0,80);
                for(char& c:codec)if(!isalnum(static_cast<unsigned char>(c)) && c!='.' && c!='/')c=' ';
                highOffers.push_back("itag="+std::to_string(value.integer("itag"))+" fps="+std::to_string(value.integer("fps"))+" mime="+codec+" url_present="+(!url.empty()?"1":"0")+" direct="+(nativeGoogleMediaOrigin(url)?"1":"0")+" sequence_url="+(!liveSequenceUrl(url,"0").empty()?"1":"0")+" segment_marker="+(segments?"1":"0")+" cipher="+(value.get("signatureCipher") || value.get("cipher")?"1":"0"));
            }
            bool segmentedVideo=segments && mime.rfind("video/mp4",0)==0 && (mime.find("avc1.")!=std::string::npos || mime.find("hvc1.")!=std::string::npos || mime.find("hev1.")!=std::string::npos || mime.find("vp9")!=std::string::npos || mime.find("vp09")!=std::string::npos);bool adaptiveAudio=mime.rfind("audio/mp4",0)==0 && mime.find("mp4a.")!=std::string::npos;
            const bool vp9=mime.find("vp9")!=std::string::npos || mime.find("vp09")!=std::string::npos;
            const bool fileVideo=vp9 && (mime.rfind("video/webm",0)==0 || mime.rfind("video/mp4",0)==0);
            const bool opus=mime.rfind("audio/webm",0)==0 && mime.find("opus")!=std::string::npos;
            if(!adaptiveAudio && !segmentedVideo && !fileVideo && !opus)return;
            smarttube::Json clean;clean.type=smarttube::Json::Object;for(const char* key:{"itag","width","height","fps","bitrate","mimeType","url","contentLength","signatureCipher","cipher","audioTrack","colorInfo","lastModified","xtags","targetDurationSec","maxDvrDurationSec"})if(auto* field=value.get(key)){if(field->text.size()<=16384)set(clean,key,*field);}auto& list=adaptiveArray?adaptiveFormats:formats;list.children.push_back(std::move(clean));}
        else if(active=="dashManifestUrl" || active=="hlsManifestUrl" || active=="serverAbrStreamingUrl")set(data,active,std::move(value));
        else if(active=="mediaUstreamerRequestConfig"){
            auto* encoded=value.get("videoPlaybackUstreamerConfig");
            if(encoded && encoded->type==smarttube::Json::String && encoded->text.size()<=32768){
                smarttube::Json leaf,request,media;set(leaf,"videoPlaybackUstreamerConfig",std::move(*encoded));
                set(request,"mediaUstreamerRequestConfig",std::move(leaf));set(media,"mediaCommonConfig",std::move(request));
                set(root,"playerConfig",std::move(media));
            }
        }
        else if(active=="responseContext"){smarttube::Json clean;clean.type=smarttube::Json::Object;if(auto* visitor=value.get("visitorData"))if(visitor->text.size()<=8192)set(clean,"visitorData",*visitor);
            for(const auto* source:std::initializer_list<const smarttube::Json*>{&value,value.get("mainAppWebResponseContext")}){
                const auto* flag=source?source->get("loggedOut"):nullptr;
                if(!flag || flag->type!=smarttube::Json::Bool)continue;
                set(clean,"loggedOut",*flag);
                if(flag->text=="true")break;
            }
            serviceLogin=reportedLogin(value);
            set(root,active,std::move(clean));}
        else if(active=="playerMicroformatRenderer" || active=="playerStoryboardSpecRenderer" || active=="playerCaptionsTracklistRenderer"){smarttube::Json wrapper;wrapper.type=smarttube::Json::Object;set(wrapper,active,std::move(value));set(root,active=="playerMicroformatRenderer"?"microformat":active=="playerStoryboardSpecRenderer"?"storyboards":"captions",std::move(wrapper));}
        else set(root,active,std::move(value));
    }
public:
    int serviceLogin=-1;
    VideoFormatMenu listedFormats;
    std::vector<std::string> highOffers;
    static constexpr size_t WireLimit=8u*1024*1024,ObjectLimit=65536;size_t received=0,maxRetained=0;unsigned oversized=0;int offeredVideoEdge=0;smarttube::Json root;
    explicit PlayerResponseStream(bool nested=false):wrapped(nested),playerDepth(nested?0:1){root.type=data.type=smarttube::Json::Object;formats.type=adaptiveFormats.type=smarttube::Json::Array;}
    size_t append(const char* bytes,size_t count){if(bad || count>WireLimit-received){bad=true;return 0;}received+=count;
        for(size_t i=0;i<count;++i){char c=bytes[i];
            if(capturing){if(!discard){if(object.size()>=ObjectLimit)discard=true;else{object+=c;maxRetained=std::max(maxRetained,object.size());}}if(quoted){if(escaped)escaped=false;else if(c=='\\')escaped=true;else if(c=='"'){quoted=false;if(stringValue){completed();capturing=stringValue=false;active.clear();object.clear();}}}else if(c=='"')quoted=true;else if(c=='{' || c=='['){if(++depth>64){bad=true;return 0;}}else if(c=='}' || c==']'){if(!depth){bad=true;return 0;}if(--depth==captureBase){completed();capturing=false;active.clear();object.clear();}}continue;}
            if(quoted){if(escaped){escaped=false;tokenLength=sizeof(token);}else if(c=='\\'){escaped=true;}else if(c=='"'){quoted=false;pending.clear();if(tokenLength<sizeof(token)){token[tokenLength]=0;pending=selected(token);}expect=pending.empty()?0:1;}else if(tokenLength<sizeof(token))token[tokenLength++]=c;continue;}
            if(c==' ' || c=='\n' || c=='\r' || c=='\t')continue;
            if(expect==1 && c==':'){expect=2;continue;}
            if(wrapped && expect==2 && depth==1 && pending=="playerResponse" && c=='{'){playerDepth=++depth;expect=0;pending.clear();continue;}
            if(expect==2 && pending=="streamingData" && depth==playerDepth && c=='{'){streamingDepth=++depth;expect=0;pending.clear();continue;}
            if(expect==2 && depth==streamingDepth && (pending=="adaptiveFormats" || pending=="formats") && c=='['){adaptiveArray=pending=="adaptiveFormats";formatsDepth=depth+1;++depth;expect=0;pending.clear();continue;}
            bool format=c=='{' && formatsDepth && depth==formatsDepth;
            bool metadata=expect==2 && c=='{' && ((depth==playerDepth && (pending=="playbackTracking" || pending=="responseContext" || pending=="playabilityStatus" || pending=="videoDetails")) || (depth==playerDepth+2 && pending=="mediaUstreamerRequestConfig") || (depth<=4 && (pending=="playerMicroformatRenderer" || pending=="playerStoryboardSpecRenderer" || pending=="playerCaptionsTracklistRenderer")));
            bool hls=expect==2 && c=='"' && (pending=="dashManifestUrl" || pending=="hlsManifestUrl" || pending=="serverAbrStreamingUrl") && depth==streamingDepth;
            if(format || metadata || hls){active=format?"format":pending;captureBase=depth;capturing=true;discard=false;stringValue=hls;object.assign(1,c);quoted=hls;escaped=false;if(!hls)++depth;pending.clear();expect=0;continue;}
            pending.clear();expect=0;if(c=='"'){quoted=true;escaped=false;tokenLength=0;}else if(c=='{' || c=='['){if(++depth>64){bad=true;return 0;}sawRoot=true;}else if(c=='}' || c==']'){if(!depth){bad=true;return 0;}if(wrapped && depth==playerDepth)playerDepth=0;if(depth==formatsDepth)formatsDepth=0;if(depth==streamingDepth)streamingDepth=0;--depth;}
        }return bad?0:count;
    }
    bool finish(){if(bad || !sawRoot || depth || quoted || capturing)return false;set(data,"formats",std::move(formats));set(data,"adaptiveFormats",std::move(adaptiveFormats));set(root,"streamingData",std::move(data));return true;}
    static size_t write(char* bytes,size_t size,size_t n,void* context){if(size && n>SIZE_MAX/size)return 0;return static_cast<PlayerResponseStream*>(context)->append(bytes,size*n);}
};
}
