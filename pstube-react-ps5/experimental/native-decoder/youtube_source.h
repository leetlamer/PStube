#pragma once
#include "../../src/shared/core.h"
#include "video_packet_stream.h"
#include "seek_bounds.h"
#include "seek_cursor.h"
#include "../../src/seek_preview.h"
#include <memory>
#include <mutex>
#include "feature_stream.h"
#include "player_response_stream.h"
#include "native_service_state.h"
#include "native_prepared_audio.h"
#include "native_transport_retry.h"
#include "native_hdr10.h"
#include "live_adaptive.h"
#include "live_dash.h"
namespace pstube_native {
inline bool NativePlaybackCompleted=false;
inline std::string NativeHistoryPlaybackUrl,NativeHistoryWatchUrl;
inline int64_t NativeHistoryPositionUs=0,NativeHistoryPlayedUs=0,NativeHistoryStartUs=0,NativeHistoryDurationUs=0;
inline smarttube::BroadcastState NativeBroadcast=smarttube::BroadcastState::Unknown;
inline std::string NativeAccessToken,NativePlaybackError,NativeStoryboardSpec,NativeStoryboardVideoId;
inline bool NativeViewerActionRequired=false;
inline bool NativeRequestedVideoLive=false;
inline std::string NativeSignedPlaybackIssue;
inline smarttube::Video NativeLastVideoInfo;
struct YouTubeSelection {smarttube::Request liveInventoryRequest;LiveAdaptiveVideo adaptiveLive,directLive,intermediateLive;std::vector<std::pair<std::string,std::string>> liveDash;unsigned livePlaylistEdge=0,awaitingLiveHeight=0;bool hdr10=false;smarttube::Video metadata;std::string description,storyboard,liveUrl,historyPlaybackUrl,historyWatchUrl;std::string videoUrl,audioUrl,agent;uint64_t videoBytes=0,audioBytes=0;int width=0,height=0,fps=0,videoItag=0,audioItag=0;int64_t durationUs=0;};
inline void retainLiveDash(YouTubeSelection& source,const smarttube::PlayerInfo& info,const smarttube::Request& request){
    if(info.status!="OK" || !info.live || !safeDashUrl(info.dash) || source.liveDash.size()>=3)return;
    for(const auto& offer:source.liveDash)if(offer.first==info.dash)return;
    source.liveDash.emplace_back(info.dash,request.userAgent);
}
inline void updateNativeStoryboard(const YouTubeSelection& source){NativeHistoryDurationUs=source.durationUs;NativeHistoryPlaybackUrl=source.historyPlaybackUrl;NativeHistoryWatchUrl=source.historyWatchUrl;if(!source.storyboard.empty()){NativeStoryboardSpec=source.storyboard;NativeStoryboardVideoId=source.metadata.id;}else if(NativeStoryboardVideoId!=source.metadata.id){NativeStoryboardSpec.clear();NativeStoryboardVideoId=source.metadata.id;}}
inline size_t ytDocument(char* bytes,size_t size,size_t n,void* opaque){auto& body=*static_cast<std::string*>(opaque);if(size && n>SIZE_MAX/size)return 0;size_t count=size*n;if(count>1024u*1024-body.size())return 0;body.append(bytes,count);return count;}
struct YtDocumentBuffer {std::string& body;size_t limit;bool exceeded=false;Log trace=nullptr;size_t nextMilestone=1024u*1024;};
inline size_t ytBoundedDocument(char* bytes,size_t size,size_t n,void* opaque){auto& buffer=*static_cast<YtDocumentBuffer*>(opaque);if(size && n>SIZE_MAX/size){buffer.exceeded=true;return 0;}size_t count=size*n;if(buffer.body.size()>buffer.limit || count>buffer.limit-buffer.body.size()){buffer.exceeded=true;return 0;}size_t needed=buffer.body.size()+count;bool growth=needed>buffer.body.capacity();if(buffer.trace && (growth || buffer.body.empty()))buffer.trace("catalog_fetch_append_begin bytes=%zu chunk=%zu capacity=%zu growth=%d",buffer.body.size(),count,buffer.body.capacity(),growth);
    buffer.body.append(bytes,count);if(buffer.trace && (growth || buffer.body.size()>=buffer.nextMilestone)){buffer.trace("catalog_fetch_append_end bytes=%zu capacity=%zu",buffer.body.size(),buffer.body.capacity());while(buffer.nextMilestone<=buffer.body.size())buffer.nextMilestone+=1024u*1024;}return count;}
inline bool ytFetch(const smarttube::Request& request,std::string& body,Log log,std::atomic<bool>* cancel=nullptr,size_t responseLimit=1024u*1024,curl_write_callback streamedWrite=nullptr,void* streamedContext=nullptr,long timeoutSeconds=25,CURLSH* accountSession=nullptr,CURL* liveConnection=nullptr,bool playlist=false,LiveSegmentHeader* sequenceHeader=nullptr,bool* refreshSegment=nullptr){if(refreshSegment)*refreshSegment=false;if(!responseLimit || responseLimit>16u*1024*1024 || body.size()>responseLimit)return false;NativeStreamWrite stream{streamedWrite,streamedContext};YtDocumentBuffer response{body,responseLimit};bool diagnostic=!liveConnection && responseLimit>1024u*1024;response.trace=diagnostic?log:nullptr;if(diagnostic)log("catalog_fetch_stage stage=curl_init_begin compression=0 limit=%zu",responseLimit);CURL* curl=liveConnection?liveConnection:curl_easy_init();if(diagnostic)log("catalog_fetch_stage stage=curl_init_end ok=%d",curl!=nullptr);if(!curl)return false;auto release=[&](){if(liveConnection)curl_easy_reset(curl);else curl_easy_cleanup(curl);};
    console_curl_setup(curl);
    if(sequenceHeader){
        if(!liveConnection || !request.httpGet || !nativeGoogleMediaOrigin(request.url) ||
           curl_easy_setopt(curl,CURLOPT_NOBODY,1L)!=CURLE_OK ||
           curl_easy_setopt(curl,CURLOPT_HEADERFUNCTION,LiveSegmentHeader::read)!=CURLE_OK ||
           curl_easy_setopt(curl,CURLOPT_HEADERDATA,sequenceHeader)!=CURLE_OK){release();return false;}
    }
    if(liveConnection){
        bool sabrPost=request.contentType=="application/x-protobuf" && nativeGoogleMediaOrigin(request.url);
        if((!request.httpGet && !sabrPost) || !request.authorization.empty() || accountSession){release();return false;}
        curl_easy_setopt(curl,CURLOPT_TCP_KEEPALIVE,1L);
        if(playlist && (curl_version_info(CURLVERSION_NOW)->features&CURL_VERSION_LIBZ))
            curl_easy_setopt(curl,CURLOPT_ACCEPT_ENCODING,"gzip");
    }
    if(diagnostic)log("catalog_fetch_stage stage=transport_setup_end");struct curl_slist* headers=nullptr;
    if(accountSession){
        bool accountOrigin=request.url.rfind("https://www.youtube.com/",0)==0 || request.url.rfind("https://youtubei.googleapis.com/",0)==0;
        const bool tvPage=request.httpGet && request.url=="https://www.youtube.com/tv";
        if(!accountOrigin || (request.authorization.empty() && !tvPage) ||
           curl_easy_setopt(curl,CURLOPT_SHARE,accountSession)!=CURLE_OK ||
           curl_easy_setopt(curl,CURLOPT_COOKIEFILE,"")!=CURLE_OK){release();return false;}
    }
    auto append=[&](const char* text){auto* next=curl_slist_append(headers,text);if(!next)return false;headers=next;return true;};
    // A media GET uses curl's default Accept header. API and binary POSTs
    // still send their explicit content type and client headers.
    bool mediaGet=liveConnection && request.httpGet && request.clientNumber.empty() &&
        request.clientVersion.empty() && request.visitorData.empty() && request.accept=="application/json";
    bool headerOk=mediaGet || (append(("Content-Type: "+request.contentType).c_str()) && append(("Accept: "+request.accept).c_str()));
    if(mediaGet && playlist && request.revalidatePlaylist)headerOk=headerOk && append("Cache-Control: no-cache");
    if(!request.authorization.empty())headerOk=headerOk && append(("Authorization: "+request.authorization).c_str());
    std::string number="X-YouTube-Client-Name: "+request.clientNumber,version="X-YouTube-Client-Version: "+request.clientVersion;
    if(!request.clientNumber.empty())headerOk=headerOk && append(number.c_str());if(!mediaGet)headerOk=headerOk && append(version.c_str());
    if(!request.visitorData.empty()){std::string visitor="X-Goog-Visitor-Id: "+request.visitorData;headerOk=headerOk && append(visitor.c_str());}
    if(!headerOk){if(liveConnection)log("native_live_http_setup_failed stage=headers");curl_slist_free_all(headers);release();return false;}
    curl_easy_setopt(curl,CURLOPT_URL,request.url.c_str());if(request.httpGet && request.url.rfind("https://www.youtube.com/api/stats/",0)==0)curl_easy_setopt(curl,CURLOPT_REFERER,"https://www.youtube.com/tv");curl_easy_setopt(curl,CURLOPT_USERAGENT,request.userAgent.c_str());curl_easy_setopt(curl,CURLOPT_HTTPHEADER,headers);
    if(request.httpGet && streamedWrite)curl_easy_setopt(curl,CURLOPT_FAILONERROR,1L);
    if(!request.httpGet){curl_easy_setopt(curl,CURLOPT_POSTFIELDS,request.body.c_str());curl_easy_setopt(curl,CURLOPT_POSTFIELDSIZE_LARGE,static_cast<curl_off_t>(request.body.size()));}
    curl_easy_setopt(curl,CURLOPT_CAINFO,"/app0/fixtures/pstube-ca.pem");CURLcode trust=nativeTrust(curl);if(trust==CURLE_OUT_OF_MEMORY && liveConnection && request.httpGet && !(cancel && cancel->load()))trust=nativeTrust(curl);if(trust!=CURLE_OK){if(liveConnection)log("native_live_http_setup_failed stage=trust curl=%d",int(trust));curl_slist_free_all(headers);release();return false;}curl_easy_setopt(curl,CURLOPT_SSL_VERIFYPEER,1L);curl_easy_setopt(curl,CURLOPT_SSL_VERIFYHOST,2L);
    curl_easy_setopt(curl,CURLOPT_PROTOCOLS_STR,"https");curl_easy_setopt(curl,CURLOPT_FOLLOWLOCATION,request.httpGet && request.authorization.empty() && !accountSession && !sequenceHeader?1L:0L);curl_easy_setopt(curl,CURLOPT_MAXREDIRS,3L);curl_easy_setopt(curl,CURLOPT_REDIR_PROTOCOLS_STR,"https");curl_easy_setopt(curl,CURLOPT_PROXY,"");curl_easy_setopt(curl,CURLOPT_NOSIGNAL,1L);
    curl_easy_setopt(curl,CURLOPT_CONNECTTIMEOUT,std::min(10L,std::max(1L,timeoutSeconds)));curl_easy_setopt(curl,CURLOPT_TIMEOUT,std::max(1L,timeoutSeconds));curl_easy_setopt(curl,CURLOPT_WRITEFUNCTION,streamedWrite?NativeStreamWrite::write:ytBoundedDocument);curl_easy_setopt(curl,CURLOPT_WRITEDATA,streamedWrite?static_cast<void*>(&stream):static_cast<void*>(&response));
    if(cancel){curl_easy_setopt(curl,CURLOPT_NOPROGRESS,0L);curl_easy_setopt(curl,CURLOPT_XFERINFODATA,cancel);curl_easy_setopt(curl,CURLOPT_XFERINFOFUNCTION,+[](void* opaque,curl_off_t,curl_off_t,curl_off_t,curl_off_t)->int{return static_cast<std::atomic<bool>*>(opaque)->load()?1:0;});}
    if(diagnostic)log("catalog_fetch_stage stage=perform_begin compression=0");
    CURLcode route=nativeNetwork(curl);bool youtubeOrigin=request.url.compare(0,24,"https://www.youtube.com/")==0 || request.url.rfind("https://youtubei.googleapis.com/",0)==0 || request.url.rfind("https://s.youtube.com/",0)==0;
    bool googleMedia=nativeGoogleMediaOrigin(request.url);if(route==CURLE_OK && (youtubeOrigin || googleMedia))route=nativeAccountTrust(curl);
    CURLcode rc=route==CURLE_OK?curl_easy_perform(curl):route;
    bool cancelled=cancel && cancel->load();
    auto retry=liveSegmentRetry(mediaGet,streamedWrite!=nullptr,youtubeOrigin || googleMedia,
                                stream.accepted,body.empty(),cancelled,rc);
    if(route==CURLE_OK && retry!=LiveSegmentRetry::None){
        long firstStatus=0,firstVerify=-1;
        curl_easy_getinfo(curl,CURLINFO_RESPONSE_CODE,&firstStatus);
        curl_easy_getinfo(curl,CURLINFO_SSL_VERIFYRESULT,&firstVerify);
        bool fullTrust=retry==LiveSegmentRetry::FullTrust;
        log("native_live_segment_retry curl=%d http=%ld verify=%ld full_trust=%d",int(rc),firstStatus,firstVerify,fullTrust);
        if(!fullTrust)sceKernelUsleep(50000);
        if(!(cancel && cancel->load()) && (!fullTrust || nativeAccountFullTrust(curl)==CURLE_OK)){
            rc=curl_easy_perform(curl);
            log("native_live_segment_retry_end curl=%d accepted_bytes=%zu",int(rc),stream.accepted);
        }
    }else if(route==CURLE_OK && !(playlist && !streamedWrite) && nativeRetryMediaGet(request.httpGet,googleMedia,stream.accepted,body.empty(),rc,cancelled)){
        log("native_live_transport_retry rc=%d accepted_bytes=0 retry=1",int(rc));
        curl_easy_setopt(curl,CURLOPT_FRESH_CONNECT,1L);rc=curl_easy_perform(curl);
    }
    if(route==CURLE_OK && rc==CURLE_PEER_FAILED_VERIFICATION && youtubeOrigin && body.empty() && !streamedWrite && !(cancel && cancel->load()) && nativeAccountFullTrust(curl)==CURLE_OK){log("youtube_api_trust_fallback verification_preserved=1");rc=curl_easy_perform(curl);}
    if(diagnostic)log("catalog_fetch_stage stage=perform_end curl_rc=%d bytes=%zu",static_cast<int>(rc),body.size());long status=0,verify=-1;curl_easy_getinfo(curl,CURLINFO_RESPONSE_CODE,&status);curl_easy_getinfo(curl,CURLINFO_SSL_VERIFYRESULT,&verify);
    if(liveConnection){
        long connects=0;curl_off_t wire=0,timeUs=0;
        curl_easy_getinfo(curl,CURLINFO_NUM_CONNECTS,&connects);
        curl_easy_getinfo(curl,CURLINFO_SIZE_DOWNLOAD_T,&wire);
        curl_easy_getinfo(curl,CURLINFO_TOTAL_TIME_T,&timeUs);
        log("native_live_http playlist=%d status=%ld curl=%d connects=%ld wire_bytes=%lld delivered_bytes=%zu elapsed_us=%lld",playlist,status,int(rc),connects,(long long)wire,stream.accepted,(long long)timeUs);
    }
    if(refreshSegment && liveConnection && mediaGet && streamedWrite && route==CURLE_OK)
        *refreshSegment=canRefreshLiveSegment(rc,status,stream.accepted,cancel && cancel->load());
    curl_slist_free_all(headers);release();if(!liveConnection)log("youtube_api curl_rc=%d http_status=%ld tls_verify=%ld bytes=%zu response_limit=%zu oversized=%d",static_cast<int>(rc),status,verify,body.size(),responseLimit,response.exceeded);return rc==CURLE_OK && (status==200 || (status==204 && request.httpGet && (request.url.rfind("https://www.youtube.com/api/stats/",0)==0 || request.url.rfind("https://s.youtube.com/api/stats/",0)==0))) && verify==0;
}
struct NativeCommunityCounts{std::string likes,dislikes,views;};
inline std::map<std::string,NativeCommunityCounts> NativeCommunityCache;inline uint64_t NativeCommunityLastRequest=0;
inline std::mutex NativeCommunityMutex;
inline void clearCommunityCounts(){
    std::lock_guard<std::mutex> lock(NativeCommunityMutex);
    NativeCommunityCache.clear();
}
inline bool nativeCommunityMetrics(smarttube::Video& video,Log log,std::atomic<bool>* cancelled=nullptr){
    if(video.id.size()!=11 || video.id.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_-")!=std::string::npos)return false;
    std::lock_guard<std::mutex> lock(NativeCommunityMutex);
    if(cancelled && cancelled->load())return false;
    auto found=NativeCommunityCache.find(video.id);if(found==NativeCommunityCache.end()){
        timespec stamp{};clock_gettime(CLOCK_MONOTONIC,&stamp);uint64_t now=uint64_t(stamp.tv_sec)*1000000+stamp.tv_nsec/1000;
        if(NativeCommunityLastRequest && now<NativeCommunityLastRequest+650000){unsigned wait=unsigned(NativeCommunityLastRequest+650000-now);while(wait && !(cancelled && cancelled->load())){unsigned part=std::min(wait,50000u);sceKernelUsleep(part);wait-=part;}}if(cancelled && cancelled->load())return false;
        clock_gettime(CLOCK_MONOTONIC,&stamp);NativeCommunityLastRequest=uint64_t(stamp.tv_sec)*1000000+stamp.tv_nsec/1000;
        smarttube::Request request;request.httpGet=true;request.url="https://returnyoutubedislikeapi.com/votes?videoId="+video.id;request.userAgent="PStube PS5";std::string body,error;smarttube::Json json;NativeCommunityCounts counts;
        if(ytFetch(request,body,log,cancelled,16384,nullptr,nullptr,3) && smarttube::parseJson(body,json,error) && json.string("id")==video.id){
            auto number=[&](const char* key){const auto* value=json.get(key);if(!value || value->text.empty() || value->text.size()>20 || value->text.find_first_not_of("0123456789")!=std::string::npos)return std::string();return value->text;};counts.likes=number("likes");counts.dislikes=number("dislikes");counts.views=number("viewCount");}
        if(counts.likes.empty() && counts.dislikes.empty() && counts.views.empty())return false;
        if(NativeCommunityCache.size()>=256)NativeCommunityCache.erase(NativeCommunityCache.begin());found=NativeCommunityCache.emplace(video.id,std::move(counts)).first;
    }
    if(video.likes.empty())video.likes=found->second.likes;if(video.dislikes.empty() && !found->second.dislikes.empty())video.dislikes="~"+found->second.dislikes;if(video.views.empty() && !found->second.views.empty())video.views=found->second.views+" views";return !video.likes.empty() || !video.dislikes.empty();
}
inline uint64_t ytLength(const smarttube::Json& json,int itag,const std::string& url){auto* data=json.get("streamingData");auto* formats=data?data->get("adaptiveFormats"):nullptr;if(!formats || url.empty())return 0;
    uint64_t found=0;for(const auto& item:formats->children)if(item.integer("itag")==itag){const auto* candidate=item.get("url");if(!candidate || candidate->type!=smarttube::Json::String || candidate->text!=url)continue;std::string text=item.string("contentLength");if(text.empty())return 0;char* end=nullptr;errno=0;unsigned long long n=strtoull(text.c_str(),&end,10);if(errno || !end || *end || !n || n>INT64_MAX || (found && found!=n))return 0;found=n;}return found;}
struct YouTubePictureObserver {
    NativePresenter& presenter;Log log;unsigned count=0;bool nonblack=false;
    static bool consume(void* context,const SceVideodec2OutputInfo& out){auto& self=*static_cast<YouTubePictureObserver*>(context);
        if((out.frame_format!=0 && out.pitch_bytes!=2*out.pitch) || !out.buffer || out.pitch<out.width || !out.width || !out.height)return false;
        if(!self.count || (!self.nonblack && self.count%30==0)){unsigned low=255,high=0;uint64_t sum=0,samples=0;auto* luma=static_cast<const uint8_t*>(out.buffer);
            for(unsigned y=0;y<out.height;y+=16)for(unsigned x=0;x<out.width;x+=16){unsigned value=luma[static_cast<size_t>(y)*out.pitch+x];if(value<low)low=value;if(value>high)high=value;sum+=value;++samples;}
            self.nonblack=samples && high>24;self.log("youtube_luma samples=%llu min=%u max=%u mean=%llu nonblack=%d",(unsigned long long)samples,low,high,(unsigned long long)(samples?sum/samples:0),self.nonblack);}
        ++self.count;return self.presenter.frame(out);
    }
};
inline bool validTestVideoId(const char* text){
    if(!text || strlen(text)!=11)return false;
    for(unsigned i=0;i<11;++i){char c=text[i];if(!((c>='a' && c<='z') || (c>='A' && c<='Z') || (c>='0' && c<='9') || c=='_' || c=='-'))return false;}
    return true;
}
inline bool loadTestVideoId(char (&id)[12],Log log){
    memcpy(id,"aqz-KE-bpKQ",12);
    FILE* file=fopen("/data/pstube-react-native-video-id.txt","rb");
    if(!file){log("youtube_test_source id=%s configured=0",id);return true;}
    char bytes[32]{};size_t n=fread(bytes,1,sizeof(bytes),file);bool ok=!ferror(file) && feof(file);fclose(file);
    while(n && (bytes[n-1]=='\n' || bytes[n-1]=='\r'))--n;
    ok=ok && n==11;if(ok){bytes[n]=0;ok=validTestVideoId(bytes);}
    if(!ok){log("youtube_test_source invalid_config=1");return false;}
    memcpy(id,bytes,11);id[11]=0;log("youtube_test_source id=%s configured=1",id);return true;
}
} // namespace pstube_native
#include "tv_config_fetch.h"
namespace pstube_native {
inline bool NativeResolveTransient=false;inline std::string NativeTvVisitor;
inline bool resolveYouTubeOnce(YouTubeSelection& selection,Log log,const char* videoId="aqz-KE-bpKQ",unsigned maxHeight=1440,smarttube::PlaybackScreen screen={}){std::string visitor,error;NativeTvVisitor.clear();NativePlaybackError.clear();NativeBroadcast=smarttube::BroadcastState::Unknown;NativeResolveTransient=false;selection={};NativeLastVideoInfo={};NativeVideoDescription.clear();
    NativeViewerActionRequired=false;
    NativeSignedPlaybackIssue.clear();
    if(maxHeight!=1080 && maxHeight!=1440 && maxHeight!=2160)return false;unsigned maxWidth=maxHeight==2160?3840:maxHeight==1440?2560:1920;
    if(!validTestVideoId(videoId)){log("youtube_test_source invalid_id=1");return false;}
    if(NativeFeaturesVideoId!=videoId){NativeFeaturesVideoId=videoId;++NativeCommentRevision;NativeComments.clear();NativeCommentsVideoId.clear();NativeCommentsContinuation.clear();NativeCommentsStatus.clear();NativeCommentSelected=0;NativeFeatures={};NativeNextFetched=false;NativeChannelImage.reset();NativeCaptions.clear();NativeCaptionIndex=-1;NativeFeatureStatus.clear();NativeOpenChannel.clear();}
    log("youtube_cpp_runtime_probe begin=1");smarttube::Json sanity;if(!smarttube::parseJson("{\"ok\":true}",sanity,error))return false;log("youtube_cpp_runtime_probe ok=1");
    // Player responses carry server-issued visitor context; avoid allocating a whole search catalog in the native probe.
    static TvConfigCache cache;
    const auto& tvConfig=cache.config;
    PlaybackTvSession session(!NativeAccessToken.empty());
    bool retryTv=false;
    std::string reloadVisitor;
    for(unsigned attempt=0;attempt<smarttube::AnonymousProfiles+1;++attempt){
        if(attempt==1 && !retryTv)continue;
        unsigned profile=attempt?attempt-1:0;
        const bool usePageVisitor=attempt==1 && profile==0 && !reloadVisitor.empty();
        auto request=smarttube::anonymousPlayerRequest(videoId,profile,usePageVisitor?reloadVisitor:visitor,tvConfig.version,tvConfig.timestamp,screen);
        if(profile==0 && !NativeAccessToken.empty())request.authorization="Bearer "+NativeAccessToken;
        std::string body;PlayerResponseStream parser;
        log("youtube_profile_begin profile=%u authenticated=%d refreshed_tv=%d",profile,!request.authorization.empty(),profile==0 && (!tvConfig.version.empty() || tvConfig.timestamp));
        bool fetched=ytFetch(request,body,log,nullptr,PlayerResponseStream::WireLimit,PlayerResponseStream::write,&parser,25,profile==0?session.handle:nullptr);bool parsed=fetched && parser.finish();log("youtube_player_document fetched=%d parsed=%d wire_bytes=%zu retained_max=%zu discarded_objects=%u",fetched,parsed,parser.received,parser.maxRetained,parser.oversized);smarttube::Json json=std::move(parser.root);
        if(!parsed){NativeResolveTransient=true;log("youtube_profile_parse profile=%u ok=0",profile);continue;}
        if(profile==0 && session.handle){
            const auto* ctx=json.get("responseContext");
            const auto* flag=ctx?ctx->get("loggedOut"):nullptr;
            log("youtube_tv_session attempt=%u logged_out=%d",attempt,flag?(flag->text=="true"?1:0):-1);
        }
        if(auto* context=json.get("responseContext")){std::string issued=context->string("visitorData");if(!issued.empty() && issued.size()<=8192){visitor=issued;if(profile==0)NativeTvVisitor=issued;}}
        auto info=smarttube::playerInfo(json);
        if((!info.videoId.empty() || info.status=="OK") && info.videoId!=videoId){
            log("youtube_profile_mismatch requested=%.11s returned=%.11s",videoId,info.videoId.c_str());
            continue;
        }
        if(info.videoId==videoId && info.live)NativeRequestedVideoLive=true;
        NativeFeatures.player(json);log("youtube_profile profile=%s status=%.80s streams=%zu id=%.11s live_flag=%d ended=%d hls=%d reason=%.180s",smarttube::anonymousProfileName(profile),info.status.c_str(),info.streams.size(),videoId,info.live,info.broadcast==smarttube::BroadcastState::Ended,!info.hls.empty(),info.reason.c_str());if(info.status=="OK" && info.videoId==videoId && info.broadcast==smarttube::BroadcastState::Ended)
            NativeBroadcast=info.broadcast; // Still try the replay formats before showing the ended poster.
        if(info.videoId==videoId && info.live){
            retainLiveDash(selection,info,request);
            considerLiveRoutes(selection.adaptiveLive,selection.directLive,info,request,maxHeight,&selection.intermediateLive);
            log("native_live_formats profile=%u offered_edge=%d compatible_edge=%u",profile,parser.offeredVideoEdge,selection.adaptiveLive.quality());
        }if(info.status=="OK" && info.videoId==videoId && info.live && !info.hls.empty()){
            if(request.authorization.empty() && profile!=0)selection.liveInventoryRequest=request;
            selection.liveUrl=info.hls;selection.height=int(maxHeight);selection.agent=request.userAgent;selection.metadata.id=videoId;selection.metadata.title=info.title;NativeFeatures.apply(selection.metadata);NativeLastVideoInfo=selection.metadata;log("native_live_manifest_detected supported_playback=1 experimental_avc_aac=1");return true;}if(info.status!="OK"){
            NativePlaybackError=info.reason.empty()?info.status:info.reason;
            if(!request.authorization.empty())NativeSignedPlaybackIssue=NativePlaybackError;
            if((info.videoId.empty() || info.videoId==videoId) && info.broadcast!=smarttube::BroadcastState::Unknown)NativeBroadcast=info.broadcast;
            if(requiresViewerAction(info.status)){
                NativeResolveTransient=false;
                NativeViewerActionRequired=selection.height==0;
                if(!request.authorization.empty())NativeSignedPlaybackIssue.clear();
                log("youtube_resolve_stopped status=%.32s authenticated=%d retained_height=%d viewer_action=%d",
                    info.status.c_str(),!request.authorization.empty(),selection.height,NativeViewerActionRequired);
                break;
            }
            if(attempt==0 && info.reason.find("reload")!=std::string::npos){
                timespec now{};
                clock_gettime(CLOCK_MONOTONIC,&now);
                retryTv=cache.refresh(now.tv_sec,log,session.handle,&reloadVisitor);
                retryTv=retryTv || (!visitor.empty() && request.visitorData!=visitor);
                log("youtube_tv_reload retry=%d signed_session=%d issued_visitor=%d page_visitor=%d changed_visitor=%d",retryTv,session.handle!=nullptr,!visitor.empty(),!reloadVisitor.empty(),!reloadVisitor.empty() && reloadVisitor!=visitor);
            }
            continue;
        }int v=-1,a=-1,vs=-1,as=-1,aac=-1,aacScore=-1;unsigned signature=0,hdrStreams=0,maxVp9Height=0;
        for(size_t i=0;i<info.streams.size();++i){const auto& s=info.streams[i];if(s.requiresSignature){++signature;continue;}if(!s.adaptive || s.url.compare(0,8,"https://"))continue;
            bool vp9=s.mime.find("vp9")!=std::string::npos || s.mime.find("vp09")!=std::string::npos;bool hdr=s.mime.find("vp09.02")!=std::string::npos || s.mime.find("vp9.2")!=std::string::npos;if(vp9){maxVp9Height=std::max(maxVp9Height,unsigned(std::max(0,s.height)));if(hdr)++hdrStreams;}
            if(vp9 && (!hdr || (NativeHdrEnabled && NativeHdrEligible && !NativeHdrFailedForVideo && s.bt2020Pq && s.height>=1440)) && (s.mime.find("video/webm")!=std::string::npos || s.mime.find("video/mp4")!=std::string::npos) && s.height>=360 && s.height<=static_cast<int>(maxHeight) && s.width>0 && s.width<=static_cast<int>(maxWidth) && s.fps>0 && s.fps<=60 && ytLength(json,s.itag,s.url)){int score=s.height*100+s.fps+(hdr?64:0);if(score>vs){vs=score;v=static_cast<int>(i);}}
            if(s.mime.find("audio/mp4")!=std::string::npos && s.mime.find("mp4a")!=std::string::npos && !s.autoDubbed && ytLength(json,s.itag,s.url)){int score=s.bitrate+(s.audioDefault?1000000:0);if(score>aacScore){aacScore=score;aac=static_cast<int>(i);}}
            if(s.mime.find("audio/webm")!=std::string::npos && s.mime.find("opus")!=std::string::npos && !s.autoDubbed && ytLength(json,s.itag,s.url)){int score=s.bitrate+(s.audioDefault?1000000:0);if(score>as){as=score;a=static_cast<int>(i);}}
        }
        if(aac>=0)a=aac;
        log("youtube_candidates video=%d audio=%d signature_required=%u max_offered_vp9_height=%u hdr_streams=%u requested_height=%u hdr_path_available=1",v,a,signature,maxVp9Height,hdrStreams,maxHeight);if(v<0 || a<0)continue;const auto& video=info.streams[v];const auto& audio=info.streams[a];
        YouTubeSelection candidate;candidate.hdr10=video.bt2020Pq && (video.mime.find("vp09.02")!=std::string::npos || video.mime.find("vp9.2")!=std::string::npos);
        if(auto* boards=json.get("storyboards"))if(auto* renderer=boards->get("playerStoryboardSpecRenderer"))candidate.storyboard=renderer->string("spec");
        if(!NativeAccessToken.empty())if(auto* tracking=json.get("playbackTracking")){if(auto* item=tracking->get("videostatsPlaybackUrl"))candidate.historyPlaybackUrl=item->string("baseUrl");if(auto* item=tracking->get("videostatsWatchtimeUrl"))candidate.historyWatchUrl=item->string("baseUrl");}
        log("youtube_tracking_available playback=%d watchtime=%d profile=%u authenticated=%d",!candidate.historyPlaybackUrl.empty(),!candidate.historyWatchUrl.empty(),profile,!NativeAccessToken.empty());candidate.metadata.id=videoId;candidate.metadata.title=info.title;
        if(auto* details=json.get("videoDetails")){candidate.durationUs=std::min(43200u,probe::SeekStoryboard::number(details->string("lengthSeconds")))*1000000LL;candidate.description=details->string("shortDescription").substr(0,4096);candidate.metadata.channel=details->string("author");candidate.metadata.views=details->string("viewCount");}
        if(auto* micro=json.get("microformat"))if(auto* details=micro->get("playerMicroformatRenderer"))candidate.metadata.published=details->string("publishDate");
        NativeFeatures.apply(candidate.metadata);candidate.videoUrl=video.url;candidate.audioUrl=audio.url;candidate.agent=request.userAgent;candidate.videoBytes=ytLength(json,video.itag,video.url);candidate.audioBytes=ytLength(json,audio.itag,audio.url);candidate.width=video.width;candidate.height=video.height;candidate.fps=video.fps;candidate.videoItag=video.itag;candidate.audioItag=audio.itag;
        log("youtube_selected video_itag=%d audio_itag=%d width=%d height=%d fps=%d video_bytes=%llu audio_bytes=%llu",video.itag,audio.itag,video.width,video.height,video.fps,(unsigned long long)candidate.videoBytes,(unsigned long long)candidate.audioBytes);if(candidate.height>selection.height || (candidate.height==selection.height && candidate.fps>selection.fps))selection=std::move(candidate);
        if(selection.height==static_cast<int>(maxHeight)){NativePlaybackError.clear();if(NativeBrandingTitles.count(selection.metadata.id))selection.metadata.title=NativeBrandingTitles[selection.metadata.id];NativeLastVideoInfo=selection.metadata;NativeVideoDescription=selection.description;updateNativeStoryboard(selection);return true;}
    }if(selection.height>0){NativePlaybackError.clear();if(NativeBrandingTitles.count(selection.metadata.id))selection.metadata.title=NativeBrandingTitles[selection.metadata.id];NativeLastVideoInfo=selection.metadata;NativeVideoDescription=selection.description;updateNativeStoryboard(selection);return true;}return false;
}
inline bool resolveYouTube(YouTubeSelection& selection,Log log,const char* videoId="aqz-KE-bpKQ",unsigned maxHeight=1440,smarttube::PlaybackScreen screen={}){
    if(resolveYouTubeOnce(selection,log,videoId,maxHeight,screen))return true;
    if(!NativeResolveTransient || NativeBroadcast!=smarttube::BroadcastState::Unknown)return false;
    log("youtube_resolve_retry transient=1 maximum_retries=1");sceKernelUsleep(250000);
    return resolveYouTubeOnce(selection,log,videoId,maxHeight,screen);
}
inline bool probeYouTubeVideo(DecoderApi& api,NativePresenter& presenter,const YouTubeSelection& source,Log log,uint64_t (*clockUs)()){
    HttpRangeReader reader(log,source.videoBytes);reader.setRecoveryRetries(2);reader.setByteBudget(32u*1024*1024);bool ok=reader.openHttps(source.videoUrl.c_str(),"/app0/fixtures/pstube-ca.pem",source.agent.c_str());log("youtube_media_source_open ok=%d",ok);auto* bytes=ok?static_cast<uint8_t*>(av_malloc(65536)):nullptr;
    auto* io=bytes?avio_alloc_context(bytes,65536,0,&reader,HttpRangeReader::avRead,nullptr,HttpRangeReader::avSeek):nullptr;AVFormatContext* format=io?avformat_alloc_context():nullptr;AVPacket* packet=av_packet_alloc();int track=-1;ok=ok && format && packet;
    if(ok){io->seekable=AVIO_SEEKABLE_NORMAL;format->pb=io;format->flags|=AVFMT_FLAG_CUSTOM_IO;int rc=avformat_open_input(&format,nullptr,nullptr,nullptr);log("youtube_video_open rc=%d",rc);ok=rc>=0;}
    if(ok){track=av_find_best_stream(format,AVMEDIA_TYPE_VIDEO,-1,-1,nullptr,0);ok=track>=0 && format->streams[track]->codecpar->codec_id==AV_CODEC_ID_VP9 && format->streams[track]->codecpar->width==source.width && format->streams[track]->codecpar->height==source.height;}
    int64_t selectedPts=-1;bool found=false;for(unsigned i=0;ok && i<1800 && reader.transferredBytes()<=32u*1024*1024;++i){int rc=av_read_frame(format,packet);if(rc<0){ok=false;break;}if(packet->stream_index==track && packet->pts!=AV_NOPTS_VALUE && (packet->flags&AV_PKT_FLAG_KEY)){int64_t pts=av_rescale_q(packet->pts,format->streams[track]->time_base,AVRational{1,1000000});if(pts>=10000000){selectedPts=pts;found=true;break;}}av_packet_unref(packet);}ok=ok && found && (packet->flags&AV_PKT_FLAG_KEY);
    AccessUnit units[8]{};unsigned count=0;if(ok)ok=splitVp9(packet->data,packet->size,units,count) && count>=1 && units[0].size>0 && (units[0].bytes[0]&0xfc)==0x80 && (units[0].bytes[0]&2);
    log("youtube_keyframe ready=%d bytes=%d access_units=%u source_pts_us=%lld scan_budget_bytes=%u",ok,packet?packet->size:0,count,(long long)selectedPts,32u*1024*1024);
    if(ok){presenter.resetMetrics();DecoderSession decoder(api,log,clockUs);ok=decoder.open(source.width,source.height,false);YouTubePictureObserver observer{presenter,log};decoder.setConsumer(YouTubePictureObserver::consume,&observer);bool got=false;
        for(unsigned i=0;ok && i<8;++i)ok=decoder.submit(units[0].bytes,units[0].size,i,got);if(ok)ok=decoder.drain(got);ok=ok && decoder.results().pictures>0 && observer.nonblack;bool closed=decoder.close();ok=ok && closed;presenter.report(source.width,source.height);if(ok)sceKernelUsleep(3000000);}
    av_packet_free(&packet);avformat_close_input(&format);if(io){av_freep(&io->buffer);avio_context_free(&io);}else av_free(bytes);reader.cancel();reader.report();log("youtube_first_picture_result ok=%d repeated_keyframe=1 audio_output=0",ok && reader.healthy());return ok && reader.healthy();
}
inline bool vp9Shown(const AccessUnit& unit,bool& shown){if(!unit.bytes || !unit.size || ((unit.bytes[0]&0xf0)!=0x80 && (unit.bytes[0]&0xf0)!=0x90))return false;shown=(unit.bytes[0]&8)||(unit.bytes[0]&2);return true;}
}
#include "decode_ahead.h"
#include "video_rebuffer.h"
namespace pstube_native {
struct YouTubePcmCapture {int16_t* samples=nullptr;uint64_t frames=0,startFrame=0;MediaPcm* sink=nullptr;std::atomic<bool> cancel{false};std::atomic<uint64_t> wireBytes{0};HttpRangeReader* preparedReader=nullptr;YouTubeAudioResources* preparedDecoder=nullptr;};
inline bool probeYouTubeAudio(const YouTubeSelection&,Log,uint64_t (*)(),bool,YouTubePcmCapture*);
struct YouTubeMotionSink {
    NativePresenter& presenter;Log log;uint64_t (*clockUs)();YouTubePictureObserver observer;
    bool steadyClock=false;uint64_t maxClockDrift=0;
    MediaPcm* audio=nullptr;bool shown=true,pending=false;int64_t pts=0,firstPts=-1,lastPts=-1;uint64_t origin=0,displayed=0,hiddenOutputs=0;
    YouTubeMotionSink(NativePresenter& p,Log l,uint64_t (*timer)()):presenter(p),log(l),clockUs(timer),observer{p,l}{}
    static bool consume(void* context,const SceVideodec2OutputInfo& out){auto& self=*static_cast<YouTubeMotionSink*>(context);if(!self.shown){++self.hiddenOutputs;return true;}
        if(!self.pending || self.pts<0 || (self.lastPts>=0 && self.pts<=self.lastPts)){self.log("youtube_motion_pts_error=1");return false;}
        bool first=self.firstPts<0;if(first){self.firstPts=self.pts;self.origin=self.clockUs();self.log("youtube_playback_anchor source_pts_us=%lld clock_us=%llu",(long long)self.firstPts,(unsigned long long)self.origin);}
        uint64_t timestamp=static_cast<uint64_t>(self.pts-self.firstPts),target=self.origin+timestamp;
        if(self.audio){
            if(!self.steadyClock || first){if(!self.audio->videoTarget(timestamp,target))return false;if(first && self.steadyClock)self.origin=target;}
            else{uint64_t media=0;if(!self.audio->clockSnapshot(media)){self.log("youtube_steady_clock_unhealthy=1");return false;}
                uint64_t now=self.clockUs(),elapsed=now>=self.origin?now-self.origin:0,drift=media>elapsed?media-elapsed:elapsed-media;
                if(drift>self.maxClockDrift)self.maxClockDrift=drift;
                if(drift>250000){self.log("youtube_steady_clock_drift_limit_us=%llu",(unsigned long long)drift);return false;}
            }
        }
#ifndef PSTUBE_HTTP_HOST
        self.presenter.setPlayerTime(self.pts);
#endif
        self.presenter.setTarget(target);
        if(!YouTubePictureObserver::consume(&self.observer,out))return false;self.pending=false;if(self.lastPts<0)NativeHistoryStartUs=self.pts;if(self.lastPts>=0 && self.pts>self.lastPts && self.pts-self.lastPts<250000)NativeHistoryPlayedUs+=self.pts-self.lastPts;NativeHistoryPositionUs=self.pts;self.lastPts=self.pts;++self.displayed;return true;
    }
};
// Outlives the HTTP reader and its worker; keeps large caches off the C heap.
struct DirectVideoRangeCache {
    DecoderApi& api;Log log;DirectBlock memory;
    DirectVideoRangeCache(DecoderApi& a,Log l):api(a),log(l){}
    bool open(size_t bytes){memory.size=bytes;int rc=api.allocateDirect(0,api.directLimit(),bytes,0x4000,12,&memory.offset);if(rc){memory.offset=-1;log("video_range_cache_allocate rc=0x%08x bytes=%zu",static_cast<unsigned>(rc),bytes);return false;}rc=api.mapDirect(&memory.address,bytes,0x33,0,memory.offset,0x4000);log("video_range_cache_map rc=0x%08x bytes=%zu direct_memory=1",static_cast<unsigned>(rc),bytes);return !rc && memory.address;}
    bool close(){bool ok=true;if(memory.address){ok=api.unmap(memory.address,memory.size)==0;memory.address=nullptr;}if(memory.offset>=0){ok=(api.releaseDirect(memory.offset,memory.size)==0) && ok;memory.offset=-1;}return ok;}
    ~DirectVideoRangeCache(){close();}
};
inline bool probeMovingYouTubeVideo(DecoderApi& api,NativePresenter& presenter,const YouTubeSelection& source,Log log,uint64_t (*clockUs)(),int64_t minimumPts=10000000,bool synchronizedAudio=false,unsigned clipSeconds=5,bool streamVideo=false,bool streamAudio=false,unsigned pauseAfterPictures=0,bool decodeAhead=false,bool steadyClock=false,bool captureAudit=false,unsigned outputWaitUs=0,bool cacheTransfers=false,bool guardedOutput=false,unsigned cancelAfterPictures=0,bool* intentionallyStopped=nullptr,bool stopWhilePaused=false,bool interactive=false,int64_t* restartPts=nullptr,int* completedAction=nullptr,int64_t* lastPresented=nullptr,bool* retryLowerResolution=nullptr,const char* diagnosticTag=nullptr,bool* reachedMediaEnd=nullptr){
    if(retryLowerResolution)*retryLowerResolution=false;
    NativeSeekDestination=-1;NativeFastSeek=false;NativeQualityDestination=0;if(lastPresented)*lastPresented=-1;if(restartPts)*restartPts=-1;if(completedAction)*completedAction=0;int controlAction=0;
    bool requestedStop=false;unsigned stopAt=cancelAfterPictures;if(intentionallyStopped)*intentionallyStopped=false;
    if(interactive && (!decodeAhead || captureAudit || cancelAfterPictures || !MediaControlPoll))return false;
    if(stopWhilePaused && !cancelAfterPictures)return false;
    if(reachedMediaEnd)*reachedMediaEnd=false;
    if(cancelAfterPictures && (!decodeAhead || captureAudit || source.fps<=0 || cancelAfterPictures>=static_cast<unsigned>(source.fps)*clipSeconds))return false;
    if(guardedOutput && !decodeAhead)return false;
    if(cacheTransfers && !decodeAhead)return false;
    if(outputWaitUs && (!decodeAhead || outputWaitUs>5000))return false;
    if(captureAudit && (!decodeAhead || clipSeconds>60))return false;
    if(steadyClock && (!decodeAhead || pauseAfterPictures || clipSeconds>15))return false;
    if(decodeAhead && (!streamVideo || !synchronizedAudio))return false;
    if(clipSeconds<5 || clipSeconds>600 || (clipSeconds>15 && !streamAudio))return false;
    DirectVideoRangeCache rangeCache(api,log);size_t rangeSize=source.height>1440?4u*1024*1024:source.height>1080?1024u*1024:512u*1024;bool rangeReady=rangeCache.open(rangeSize);
    HttpRangeReader reader(log,source.videoBytes);if(rangeReady)rangeReady=reader.useExternalCache(static_cast<uint8_t*>(rangeCache.memory.address),rangeSize);reader.setClock(clockUs);reader.setRecoveryRetries(2);reader.setByteBudget((source.height>1440?(clipSeconds>300?4096ull:clipSeconds>120?2048ull:clipSeconds>60?640ull:320ull):(clipSeconds>300?1024ull:clipSeconds>120?512ull:96ull))*1024*1024);bool ok=rangeReady && source.fps>0 && source.fps<=60 && reader.openHttps(source.videoUrl.c_str(),"/app0/fixtures/pstube-ca.pem",source.agent.c_str());
    auto* bytes=ok?static_cast<uint8_t*>(av_malloc(65536)):nullptr;auto* io=bytes?avio_alloc_context(bytes,65536,0,&reader,HttpRangeReader::avRead,nullptr,HttpRangeReader::avSeek):nullptr;AVFormatContext* format=io?avformat_alloc_context():nullptr;AVPacket* packet=av_packet_alloc();int track=-1;ok=ok && format && packet;
    if(ok){io->seekable=AVIO_SEEKABLE_NORMAL;format->pb=io;format->flags|=AVFMT_FLAG_CUSTOM_IO;int rc=avformat_open_input(&format,nullptr,nullptr,nullptr);log("youtube_motion_open rc=%d",rc);ok=rc>=0;}
    if(ok){track=av_find_best_stream(format,AVMEDIA_TYPE_VIDEO,-1,-1,nullptr,0);ok=track>=0 && format->streams[track]->codecpar->codec_id==AV_CODEC_ID_VP9 && format->streams[track]->codecpar->width==source.width && format->streams[track]->codecpar->height==source.height;}
    int64_t mediaDuration=ok && format->duration!=AV_NOPTS_VALUE?format->duration:0;
    if(ok && mediaDuration<=0 && format->streams[track]->duration!=AV_NOPTS_VALUE)mediaDuration=av_rescale_q(format->streams[track]->duration,format->streams[track]->time_base,AVRational{1,1000000});
    if(ok && interactive){int64_t requested=minimumPts;minimumPts=boundedSeek(requested,mediaDuration);log("youtube_seek_bounds requested_us=%lld bounded_us=%lld duration_us=%lld",(long long)requested,(long long)minimumPts,(long long)mediaDuration);}
    if(ok && (interactive?minimumPts>0:minimumPts>30000000)){int64_t seekPts=av_rescale_q(minimumPts,AVRational{1,1000000},format->streams[track]->time_base);uint64_t begin=clockUs();int rc=av_seek_frame(format,track,seekPts,AVSEEK_FLAG_BACKWARD);log("youtube_start_seek rc=%d requested_us=%lld elapsed_us=%llu",rc,(long long)minimumPts,(unsigned long long)(clockUs()-begin));ok=rc>=0;}
#ifdef PSTUBE_NATIVE_BETA_UI
    if(ok){presenter.setBetaDuration(mediaDuration);presenter.updateBetaVideo(source.metadata);}
#endif
    bool ready=false;unsigned scanned=0;int searchRc=0;int64_t lastSearchPts=-1;
    for(;ok && scanned<1800;++scanned){searchRc=av_read_frame(format,packet);if(searchRc<0){ok=false;break;}if(packet->stream_index==track && packet->pts!=AV_NOPTS_VALUE){lastSearchPts=av_rescale_q(packet->pts,format->streams[track]->time_base,AVRational{1,1000000});if((packet->flags&AV_PKT_FLAG_KEY) && (interactive || lastSearchPts>=minimumPts)){ready=true;break;}}av_packet_unref(packet);}ok=ok && ready;
    log("youtube_keyframe_search ok=%d packets=%u limit=1800 requested_us=%lld last_pts_us=%lld read_rc=%d",ok,scanned,(long long)minimumPts,(long long)lastSearchPts,searchRc);
    unsigned playbackFrames=static_cast<unsigned>(source.fps)*clipSeconds;if(ok && interactive){playbackFrames=boundedPlaybackFrames(clipSeconds,std::max(lastSearchPts,minimumPts),mediaDuration,static_cast<unsigned>(source.fps));ok=playbackFrames>=6;log("youtube_tail_window frames=%u fps=%d first_pts_us=%lld duration_us=%lld ok=%d",playbackFrames,source.fps,(long long)lastSearchPts,(long long)mediaDuration,ok);}
    // A bounded compressed clip separates network stalls from native decode/presentation cost.
    struct Clip {
        struct Entry {size_t offset=0,size=0;int64_t pts=AV_NOPTS_VALUE;};
        DecoderApi& api;Log log;DirectBlock memory;Entry entries[1536]{};unsigned count=0;size_t bytes=0;
        Clip(DecoderApi& a,Log l):api(a),log(l){}
        bool open(){memory.size=32u*1024*1024;int rc=api.allocateDirect(0,api.directLimit(),memory.size,0x4000,12,&memory.offset);
            log("youtube_clip_allocate bytes=%zu rc=0x%08x",memory.size,static_cast<unsigned>(rc));if(rc){memory.offset=-1;return false;}
            rc=api.mapDirect(&memory.address,memory.size,0x33,0,memory.offset,0x4000);log("youtube_clip_map rc=0x%08x",static_cast<unsigned>(rc));return !rc && memory.address;}
        bool close(){bool ok=true;if(memory.address){int rc=api.unmap(memory.address,memory.size);log("youtube_clip_unmap rc=0x%08x",static_cast<unsigned>(rc));ok=!rc;memory.address=nullptr;}
            if(memory.offset>=0){int rc=api.releaseDirect(memory.offset,memory.size);log("youtube_clip_release rc=0x%08x",static_cast<unsigned>(rc));ok=ok && !rc;memory.offset=-1;}return ok;}
        ~Clip(){close();}
        bool append(const AVPacket* input){if(!memory.address || count>=1536 || input->size<=0 || static_cast<size_t>(input->size)>memory.size-bytes){log("youtube_clip_append_failure count=%u used=%zu incoming=%d",count,bytes,input->size);return false;}
            memcpy(static_cast<uint8_t*>(memory.address)+bytes,input->data,input->size);entries[count++]={bytes,static_cast<size_t>(input->size),input->pts};bytes+=input->size;return true;}
    } clip(api,log);if(ok)ok=clip.open();
    unsigned target=playbackFrames,bufferedVisible=0;uint64_t bufferBegin=clockUs();
    unsigned initialTarget=streamVideo?std::min(12u,target):target;
    while(ok && bufferedVisible<initialTarget){AccessUnit units[8]{};unsigned count=0,visible=0;ok=packet->stream_index==track && splitVp9(packet->data,packet->size,units,count);
        for(unsigned i=0;ok && i<count;++i){bool shown=false;ok=vp9Shown(units[i],shown);if(shown)++visible;}
        if(visible>1 || (visible && packet->pts==AV_NOPTS_VALUE))ok=false;
        if(ok && packet->pts!=AV_NOPTS_VALUE)packet->pts=av_rescale_q(packet->pts,format->streams[track]->time_base,AVRational{1,1000000});
        if(ok)ok=clip.append(packet);if(ok)bufferedVisible+=visible;av_packet_unref(packet);
        if(!ok || bufferedVisible>=initialTarget)break;bool next=false;
        for(unsigned i=0;i<32;++i){if(av_read_frame(format,packet)<0)break;if(packet->stream_index==track){next=true;break;}av_packet_unref(packet);}ok=next;
    }
    uint64_t bufferedWire=reader.transferredBytes();
    log("youtube_motion_prebuffer ok=%d packets=%u visible=%u bytes=%zu cap_bytes=%u elapsed_us=%llu wire_bytes=%llu",ok,clip.count,bufferedVisible,clip.bytes,32u*1024*1024,(unsigned long long)(clockUs()-bufferBegin),(unsigned long long)bufferedWire);
    // Demux resources are no longer needed while the bounded compressed clip plays.
    if(!streamVideo){av_packet_free(&packet);avformat_close_input(&format);if(io){av_freep(&io->buffer);avio_context_free(&io);}else av_free(bytes);io=nullptr;bytes=nullptr;}
    struct AudioClip {
        DecoderApi& api;Log log;MediaPcm pcm;DirectBlock memory;pthread_t writer{};bool running=false,writerOk=false,streaming=false;uint64_t startupWire=0;const YouTubeSelection* source=nullptr;uint64_t (*timer)();YouTubePcmCapture capture;std::unique_ptr<HttpRangeReader> prepared;std::unique_ptr<YouTubeAudioResources> preparedDecoder;DirectVideoRangeCache audioRange;
        AudioClip(DecoderApi& a,Log l,uint64_t (*clock)()):api(a),log(l),pcm(l,clock),timer(clock),audioRange(a,l){}
        bool allocate(){memory.size=3*1024*1024;int rc=api.allocateDirect(0,api.directLimit(),memory.size,0x4000,12,&memory.offset);log("youtube_pcm_allocate rc=0x%08x",static_cast<unsigned>(rc));if(rc){memory.offset=-1;return false;}
            rc=api.mapDirect(&memory.address,memory.size,0x33,0,memory.offset,0x4000);log("youtube_pcm_map rc=0x%08x",static_cast<unsigned>(rc));capture.samples=static_cast<int16_t*>(memory.address);return !rc && memory.address;}
        static void* feed(void* context){auto& self=*static_cast<AudioClip*>(context);self.writerOk=(self.streaming?probeYouTubeAudio(*self.source,self.log,self.timer,false,&self.capture):self.pcm.write(self.capture.samples+8192*2,static_cast<unsigned>(self.capture.frames-8192))) && self.pcm.endInput();if(!self.writerOk)self.pcm.cancel();return nullptr;}
        bool primeStream(const YouTubeSelection& selection){streaming=true;source=&selection;capture.sink=&pcm;
            if(!audioRange.open(524288))return false;prepared.reset(new HttpRangeReader(log,selection.audioBytes));if(!prepared->useExternalCache(static_cast<uint8_t*>(audioRange.memory.address),524288))return false;prepared->setClock(timer);prepared->setRecoveryRetries(2);prepared->setCancellationFlag(&capture.cancel);
            bool primed=prepared->openHttps(selection.audioUrl.c_str(),"/app0/fixtures/pstube-ca.pem",selection.agent.c_str());uint8_t first=0;primed=primed && prepared->read(&first,1)==1 && prepared->seek(0,SEEK_SET)==0;
            log("youtube_audio_transport_prime ok=%d wire_bytes=%llu owner=ui",primed,(unsigned long long)prepared->transferredBytes());if(!primed){NativePlaybackError="Audio connection could not start. Please retry the video.";reportAllocationAudit(log,"audio_prime_failed");return false;}capture.preparedReader=prepared.get();pcm.configureSampleClock(true);if(!pcm.configureCapacity(MediaPcm::StreamingReserveBlocks) || !pcm.open())return false;
            preparedDecoder.reset(new YouTubeAudioResources);if(!preparedDecoder->open(*prepared,log)){NativePlaybackError="Audio preparation failed";reportAllocationAudit(log,"audio_demux_prepare_failed");return false;}capture.preparedDecoder=preparedDecoder.get();return true;}
        bool prepareStream(const YouTubeSelection& selection){if(!preparedDecoder && !primeStream(selection))return false;
            pthread_attr_t attr;int rc=pthread_attr_init(&attr);if(rc)return false;rc=pthread_attr_setstacksize(&attr,2*1024*1024);if(!rc)rc=pthread_create(&writer,&attr,feed,this);pthread_attr_destroy(&attr);running=!rc;log("youtube_audio_producer_start rc=%d bounded_pcm_blocks=%u startup_blocks=%u",rc,MediaPcm::StreamingReserveBlocks,MediaPcm::StartupReserveBlocks);bool ready=running && pcm.prebuffer(MediaPcm::StartupReserveBlocks,30000000);if(!ready){NativePlaybackError="Audio initialization failed. Please retry the video.";reportAllocationAudit(log,"audio_prepare_failed");}startupWire=capture.wireBytes.load();return ready;}
        bool start(){if(streaming)return running && pcm.start();pcm.configureSampleClock(true);if(!pcm.configureCapacity(8) || !pcm.open() || !pcm.write(capture.samples,8192) || !pcm.start())return false;
            pthread_attr_t attr;int rc=pthread_attr_init(&attr);if(rc)return false;rc=pthread_attr_setstacksize(&attr,256*1024);if(!rc)rc=pthread_create(&writer,&attr,feed,this);pthread_attr_destroy(&attr);running=!rc;log("youtube_pcm_feeder_start rc=%d",rc);return running;}
        bool finish(bool drain){bool hadWriter=running;if(!drain){capture.cancel=true;pcm.cancel();}if(running){pthread_join(writer,nullptr);running=false;}bool ok=pcm.finish(drain && writerOk) && (!drain || writerOk);if(streaming && hadWriter)log("youtube_audio_stream_result ok=%d wire_bytes=%llu startup_wire_bytes=%llu wire_during_playback=%llu",ok,(unsigned long long)capture.wireBytes.load(),(unsigned long long)startupWire,(unsigned long long)(capture.wireBytes.load()-startupWire));return ok;}
        bool close(){bool ok=true;if(memory.address){int rc=api.unmap(memory.address,memory.size);log("youtube_pcm_unmap rc=0x%08x",static_cast<unsigned>(rc));ok=!rc;memory.address=nullptr;}if(memory.offset>=0){int rc=api.releaseDirect(memory.offset,memory.size);log("youtube_pcm_release rc=0x%08x",static_cast<unsigned>(rc));ok=ok && !rc;memory.offset=-1;}return ok;}
        ~AudioClip(){finish(false);preparedDecoder.reset();prepared.reset();close();}
    } audioClip(api,log,clockUs);
    auto prepareAudio=[&](int64_t startPts){if(!synchronizedAudio)return true;if(!streamAudio && !audioClip.allocate())return false;audioClip.capture.frames=uint64_t(target)*48000/source.fps;audioClip.capture.startFrame=static_cast<uint64_t>(startPts)*48000/1000000;
        bool ready=streamAudio?audioClip.prepareStream(source):probeYouTubeAudio(source,log,clockUs,false,&audioClip.capture);log("youtube_av_audio_prepared ok=%d start_frame=%llu frames=%llu",ready,(unsigned long long)audioClip.capture.startFrame,(unsigned long long)audioClip.capture.frames);return ready;};
    if(ok && synchronizedAudio && !interactive)ok=prepareAudio(clip.entries[0].pts);
    if(ok && streamAudio && synchronizedAudio)ok=audioClip.primeStream(source);
    VideoPacketStream stream(api,log,reader,format,packet,track,clockUs);bool oldSerialize=MediaSerializeAudioParser,oldFair=MediaFairAudioParser,oldVideoGate=MediaSerializeVideoAudio;
    if(streamVideo){MediaSerializeVideoAudio=false;MediaSerializeAudioParser=false;MediaFairAudioParser=false;log("video_stream_native_gate enabled=0 parser_audio_gate=0 packet_integrity_and_handoff_fix=1");if(ok && interactive){
        const auto& policy=nativeBufferProfile(NativeBufferLevel);
        NativeBufferedVideoUs.store(-1,std::memory_order_relaxed);
        ok=stream.configurePlayback(policy,source.fps);
        log("video_buffer_profile level=%s target_seconds=%u limit_mib=%u fps=%d",policy.name,policy.seconds,policy.videoMiB,source.fps);
    }else if(ok && source.height>1440)ok=stream.configureBuffer(96,2u*1024*1024,8u*1024*1024);if(ok)ok=stream.open();for(unsigned i=0;ok && i<clip.count;++i)ok=stream.push(static_cast<const uint8_t*>(clip.memory.address)+clip.entries[i].offset,clip.entries[i].size,clip.entries[i].pts);if(interactive && ok)ok=clip.close();}
    YouTubeMotionSink sink(presenter,log,clockUs);sink.steadyClock=steadyClock;log("youtube_clock_mode steady=%d",steadyClock);unsigned coded=0,hidden=0,compound=0,packets=0;bool pauseDone=false;VideoRebufferStats rebufferStats;
    presenter.resetMetrics();
    if(ok && decodeAhead){PictureAudit audit(api,log);static unsigned diagnosticCount=0;unsigned diagnosticIndex=0;bool diagnosticReady=false;
        if(diagnosticTag && diagnosticCount<4){diagnosticIndex=++diagnosticCount;audit.setBestEffort();diagnosticReady=audit.open(source.width,source.height,std::min(target,static_cast<unsigned>(source.fps)*20),128);log("youtube_diagnostic_capture index=%u tag=%s opened=%d requested_us=%lld frames_cap=%u encoded_cap_mib=128",diagnosticIndex,diagnosticTag,diagnosticReady,(long long)minimumPts,std::min(target,static_cast<unsigned>(source.fps)*20));}
        if(captureAudit)ok=audit.open(source.width,source.height,target,source.height>1440?256:64);
        DecodeAhead decoded(api,stream,log,clockUs,source.width,source.height,target);decoded.hdr10=source.hdr10;if(!source.hdr10 && (captureAudit || diagnosticReady))decoded.setAudit(&audit);ok=ok && decoded.setNativePipeline(nativePipelineForPlayback(source.height,interactive && minimumPts>0)) && decoded.setGuardedOutput(guardedOutput) && decoded.setCompletionWait(outputWaitUs) && decoded.setCacheTransfers(cacheTransfers);
        ok=ok && decoded.setProgressiveOptimization(!(interactive && minimumPts>0)) && (!interactive || decoded.setDiscardBefore(minimumPts));
        log("youtube_seek_decoder_mode progressive_optimization=%d requested_us=%lld native_pipeline=%u",!(interactive && minimumPts>0),(long long)minimumPts,nativePipelineForPlayback(source.height,interactive && minimumPts>0));
        ok=ok && (source.height<=1440 || decoded.configureBuffer(4,3)) && decoded.open() && decoded.start() && decoded.waitInitialized() && stream.start() && (interactive ? stream.prebuffer(std::min({target,48u,static_cast<unsigned>(source.fps)})) : (source.height<=1440 || stream.prebuffer(std::min(48u,target)))) && decoded.prebuffer();if(ok && interactive){SceVideodec2OutputInfo first{};int64_t firstPts=-1;ok=decoded.front(first,firstPts) && prepareAudio(firstPts);log("youtube_seek_landing requested_us=%lld displayed_us=%lld preroll_keyframe_us=%lld ok=%d",(long long)minimumPts,(long long)firstPts,(long long)lastSearchPts,ok);}if(ok){sink.audio=&audioClip.pcm;ok=audioClip.start();}
        struct DeliveryReserve{
            VideoPacketStream& stream;
            VideoRebufferStats& stats;
            unsigned fps;
            static int ready(void* context){
                auto& reserve=*static_cast<DeliveryReserve*>(context);
                return reserve.stream.refillReadiness(std::max(32u,reserve.stats.deliverySeconds*reserve.fps));
            }
        };
        DeliveryReserve reserve{stream,rebufferStats,static_cast<unsigned>(source.fps)};
        bool naturalTail=false;
        while(ok && sink.displayed<target){
            if(decoded.atEnd()){naturalTail=true;break;}
            if(interactive){int action=MediaControlPoll(MediaControlContext,audioClip.pcm,log,sink.displayed);if(action<0){ok=false;break;}if(action>6 || action==5){ok=false;break;}if(action>0){controlAction=action;requestedStop=true;stopAt=static_cast<unsigned>(sink.displayed);log("youtube_controller_stop pictures=%u intentional=1",stopAt);break;}}
            if(cancelAfterPictures && sink.displayed>=cancelAfterPictures){if(stopWhilePaused && !audioClip.pcm.holdPausedForStop(1000000)){ok=false;break;}requestedStop=true;log("youtube_requested_stop pictures=%llu pts_us=%lld intentional=1",(unsigned long long)sink.displayed,(long long)sink.lastPts);break;}
            if(pauseAfterPictures && !pauseDone && sink.displayed>=pauseAfterPictures){
                log("youtube_av_pause_begin pictures=%llu pts_us=%lld decode_ahead=1",(unsigned long long)sink.displayed,(long long)sink.lastPts);
                uint64_t pauseBegin=clockUs();ok=audioClip.pcm.pauseFor(2000000);pauseDone=true;log("youtube_av_pause_result ok=%d pictures=%llu decode_ahead=1 intentional=1 elapsed_us=%llu pts_us=%lld",ok,(unsigned long long)sink.displayed,(unsigned long long)(clockUs()-pauseBegin),(long long)sink.lastPts);if(!ok)break;
            }
            if(interactive && !waitForVideoBuffer(decoded,audioClip.pcm,log,clockUs,decoded.refillTarget(),rebufferStats,source.height>1440?DeliveryReserve::ready:nullptr,&reserve,3000)){naturalTail=decoded.atEnd();ok=naturalTail;break;}
            SceVideodec2OutputInfo picture{};int64_t timestamp=-1;if(!decoded.front(picture,timestamp)){naturalTail=decoded.atEnd();ok=naturalTail;break;}sink.shown=true;sink.pending=true;sink.pts=timestamp;ok=YouTubeMotionSink::consume(&sink,picture);decoded.pop();}
        uint64_t finishBegin=clockUs();bool audioOk=requestedStop?audioClip.finish(false):true;bool decodeOk=requestedStop?decoded.finishCancelled():decoded.finish(ok);bool streamOk=stream.finish();if(!requestedStop)audioOk=audioClip.finish(ok && decodeOk && streamOk);ok=ok && decodeOk && streamOk && audioOk && (sink.displayed==(requestedStop?stopAt:target) || (naturalTail && !requestedStop && mediaDuration>0 && sink.lastPts>=0 && mediaDuration-sink.lastPts<=250000)) && (sink.observer.nonblack || requestedStop);if(requestedStop)log("youtube_cancel_cleanup ok=%d elapsed_us=%llu",ok,(unsigned long long)(clockUs()-finishBegin));
        coded=decoded.coded;packets=decoded.packets;compound=decoded.superframes;hidden=decoded.hiddenInputs;sink.hiddenOutputs=decoded.hiddenOutputs;presenter.report(source.width,source.height);
        log("youtube_rebuffer_summary events=%u wait_us=%llu max_wait_us=%llu brief_waits_without_pause=%u",rebufferStats.events,(unsigned long long)rebufferStats.waitUs,(unsigned long long)rebufferStats.maxWaitUs,rebufferStats.briefWaits);
        log("youtube_decode_ahead_metrics calls=%llu total_us=%llu max_us=%llu gate_wait_us=%llu network_bytes_during_playback=%llu",(unsigned long long)decoded.metrics.calls,(unsigned long long)decoded.metrics.totalUs,(unsigned long long)decoded.metrics.maxUs,(unsigned long long)decoded.gateWait,(unsigned long long)(reader.transferredBytes()-bufferedWire));
        log("youtube_steady_clock_metrics enabled=%d max_drift_us=%llu",steadyClock,(unsigned long long)sink.maxClockDrift);
        if(captureAudit && ok){
#ifdef PSTUBE_HTTP_HOST
            ok=audit.save("/tmp/pstube-native-v200-source.ivf","/tmp/pstube-native-v200-pictures.bin");
#else
            ok=audit.save("/data/pstube-react-native-v200-source.ivf","/data/pstube-react-native-v200-pictures.bin");
#endif
        }
        if(diagnosticReady){
#ifdef PSTUBE_HTTP_HOST
            const char* captureRoot="/tmp/";
#else
            const char* captureRoot="/data/";
#endif
            char encodedPath[160],samplePath[160];snprintf(encodedPath,sizeof(encodedPath),"%spstube-react-native-v200-audit-%03u-%s-source.ivf",captureRoot,diagnosticIndex,diagnosticTag);snprintf(samplePath,sizeof(samplePath),"%spstube-react-native-v200-audit-%03u-%s-pictures.bin",captureRoot,diagnosticIndex,diagnosticTag);
            bool saved=audit.save(encodedPath,samplePath,true);log("youtube_diagnostic_saved index=%u ok=%d playback_ok=%d requested_us=%lld",diagnosticIndex,saved,ok,(long long)minimumPts);
        }
        bool auditClosed=audit.close();bool released=decoded.close();if(retryLowerResolution)*retryLowerResolution=released && auditClosed && audioOk && streamOk && decoded.canRetryLowerResolution();ok=ok && released && auditClosed;
    }else
    if(ok){DecoderSession decoder(api,log,clockUs);ok=decoder.open(source.width,source.height,false,1);decoder.setConsumer(YouTubeMotionSink::consume,&sink);if(ok && streamVideo)ok=stream.start();if(ok && synchronizedAudio){sink.audio=&audioClip.pcm;ok=audioClip.start();}
        while(ok && sink.displayed<target && (streamVideo || packets<clip.count) && coded<target*8){
            if(ok && synchronizedAudio && pauseAfterPictures && !pauseDone && sink.displayed>=pauseAfterPictures){
                log("youtube_av_pause_begin pictures=%llu pts_us=%lld",(unsigned long long)sink.displayed,(long long)sink.lastPts);
                ok=audioClip.pcm.pauseFor(2000000);pauseDone=true;log("youtube_av_pause_result ok=%d pictures=%llu",ok,(unsigned long long)sink.displayed);if(!ok)break;}
            const uint8_t* packetBytes=nullptr;size_t packetSize=0;int64_t packetPts=-1;
            if(streamVideo){if(!stream.front(packetBytes,packetSize,packetPts)){ok=false;break;}}
            else{const auto& current=clip.entries[packets];packetBytes=static_cast<const uint8_t*>(clip.memory.address)+current.offset;packetSize=current.size;packetPts=current.pts;}
            AccessUnit units[8]{};unsigned count=0,visible=0;bool shown[8]{};ok=splitVp9(packetBytes,packetSize,units,count);if(count>1)++compound;
            for(unsigned i=0;ok && i<count;++i){ok=vp9Shown(units[i],shown[i]);if(shown[i])++visible;}
            if(visible>1 || (visible && packetPts<0)){log("youtube_motion_packet_timing_unsupported visible=%u",visible);ok=false;}
            int64_t pts=packetPts;
            for(unsigned i=0;ok && i<count && sink.displayed<target;++i){sink.shown=shown[i];sink.pts=pts;sink.pending=shown[i];if(!shown[i])++hidden;bool got=false;ok=decoder.submit(units[i].bytes,units[i].size,coded++,got);
                if(ok && shown[i] && sink.pending){log("youtube_motion_depth1_delayed_output=1 coded=%u",coded);ok=false;}}
            ++packets;if(streamVideo)stream.pop();
        }
        bool streamFinished=!streamVideo || stream.finish();ok=ok && streamFinished;
        bool audioFinished=!synchronizedAudio || audioClip.finish(ok);bool closed=decoder.close();ok=ok && audioFinished && closed && sink.displayed==target && sink.observer.nonblack;presenter.report(source.width,source.height);
        const auto& timing=decoder.results();log("youtube_motion_gate_wait us=%llu",(unsigned long long)decoder.gateWaitUs());log("youtube_motion_decode pictures=%llu calls=%llu total_us=%llu max_us=%llu over_16667us=%llu network_bytes_during_playback=%llu",(unsigned long long)timing.pictures,(unsigned long long)timing.calls,(unsigned long long)timing.totalUs,(unsigned long long)timing.maxUs,(unsigned long long)timing.over60,(unsigned long long)(reader.transferredBytes()-bufferedWire));
    }
    if(streamVideo){bool stopped=stream.finish();bool released=stream.close();if(retryLowerResolution)*retryLowerResolution=*retryLowerResolution && stopped && released;ok=ok && stopped && released;}MediaSerializeAudioParser=oldSerialize;MediaFairAudioParser=oldFair;MediaSerializeVideoAudio=oldVideoGate;
    bool audioClosed=audioClip.close();bool clipClosed=clip.close();if(retryLowerResolution)*retryLowerResolution=*retryLowerResolution && audioClosed && clipClosed;ok=ok && audioClosed && clipClosed && (streamVideo || reader.transferredBytes()==bufferedWire);
    av_packet_free(&packet);avformat_close_input(&format);if(io){av_freep(&io->buffer);avio_context_free(&io);}else av_free(bytes);reader.cancel();reader.report();reader.close();bool rangeClosed=rangeCache.close();ok=ok && rangeClosed;if(retryLowerResolution)*retryLowerResolution=*retryLowerResolution && rangeClosed;
    log("youtube_motion_result ok=%d displayed=%llu target=%u coded=%u packets=%u superframes=%u hidden_inputs=%u hidden_outputs=%llu first_pts_us=%lld last_pts_us=%lld pipeline=%u audio_output=%d",ok && reader.healthy(),(unsigned long long)sink.displayed,target,coded,packets,compound,hidden,(unsigned long long)sink.hiddenOutputs,(long long)sink.firstPts,(long long)sink.lastPts,guardedOutput?nativePipelineForPlayback(source.height,interactive && minimumPts>0):1u,synchronizedAudio);bool result=ok && reader.healthy();if(reachedMediaEnd)*reachedMediaEnd=result && !requestedStop && mediaDuration>0 && sink.lastPts>=0 && mediaDuration-sink.lastPts<=250000;log("youtube_media_end reached=%d duration_us=%lld last_pts_us=%lld",reachedMediaEnd && *reachedMediaEnd,(long long)mediaDuration,(long long)sink.lastPts);if(lastPresented)*lastPresented=sink.lastPts;if(intentionallyStopped)*intentionallyStopped=result && requestedStop;
    if(result && requestedStop){if(completedAction)*completedAction=controlAction;if(restartPts && controlAction>=2){int64_t base=sink.lastPts>=0?sink.lastPts:minimumPts;*restartPts=boundedSeek((controlAction==4 || controlAction==6)?base:NativeSeekDestination>=0?NativeSeekDestination:controlAction==2?base+(NativeFastSeek?30000000:seekStep(mediaDuration)):std::max<int64_t>(0,base-(NativeFastSeek?30000000:seekStep(mediaDuration))),mediaDuration);NativeSeekDestination=-1;NativeFastSeek=false;log("youtube_seek_restart direction=%s from_us=%lld requested_us=%lld cleanup_complete=1",controlAction==4?"quality":controlAction==2?"forward":"backward",(long long)base,(long long)*restartPts);}}return result;
}
inline bool probeYouTubeAudio(const YouTubeSelection& source,Log log,uint64_t (*clockUs)()=nullptr,bool outputAudio=false,YouTubePcmCapture* capture=nullptr){
    if((outputAudio && !clockUs) || (capture && ((!capture->samples && !capture->sink) || capture->frames<8192 || capture->frames>(capture->sink?28800000u:720000u))))return false;bool convertAudio=outputAudio || capture;
    // Normal streams already own the output ring in AudioClip.
    std::unique_ptr<MediaPcm> pcm;
    if(outputAudio){pcm.reset(new(std::nothrow) MediaPcm(log,clockUs));if(!pcm)return false;}
    const bool measureLevels=!capture || !capture->sink;
    bool previousSerialize=MediaSerializeAudioParser,previousFair=MediaFairAudioParser;
    if(outputAudio){MediaSerializeAudioParser=true;MediaFairAudioParser=true;pcm->configureSampleClock(true);}
    HttpRangeReader localReader(log,source.audioBytes);HttpRangeReader& reader=capture && capture->preparedReader?*capture->preparedReader:localReader;
    if(capture && !capture->preparedReader)reader.setCancellationFlag(&capture->cancel);bool ok=capture && capture->preparedReader?reader.healthy():reader.openHttps(source.audioUrl.c_str(),"/app0/fixtures/pstube-ca.pem",source.agent.c_str());log("youtube_media_source_open ok=%d",ok);
    auto* prepared=capture?capture->preparedDecoder:nullptr;auto* bytes=ok && !prepared?static_cast<uint8_t*>(av_malloc(65536)):nullptr;
    auto* io=prepared?prepared->io:bytes?avio_alloc_context(bytes,65536,0,&reader,HttpRangeReader::avRead,nullptr,HttpRangeReader::avSeek):nullptr;
    AVFormatContext* format=prepared?prepared->format:io?avformat_alloc_context():nullptr;AVCodecContext* codec=prepared?prepared->codec:nullptr;SwrContext* resampler=prepared?prepared->resampler:nullptr;
    AVPacket* packet=prepared?prepared->packet:av_packet_alloc();AVFrame* frame=prepared?prepared->frame:av_frame_alloc();int track=prepared?prepared->track:-1;
    uint64_t samples=0,decodedSamples=0,skipRemaining=capture?capture->startFrame:outputAudio?480000:0,target=capture?capture->frames:outputAudio?144000:19200,nonzero=0;unsigned peak=0;bool audioStarted=false;ok=ok && format && packet && frame;
    if(ok && !prepared){io->seekable=AVIO_SEEKABLE_NORMAL;format->pb=io;format->flags|=AVFMT_FLAG_CUSTOM_IO;int rc=avformat_open_input(&format,nullptr,nullptr,nullptr);log("youtube_audio_open rc=%d",rc);ok=rc>=0;}
    if(ok && !prepared){track=av_find_best_stream(format,AVMEDIA_TYPE_AUDIO,-1,-1,nullptr,0);ok=track>=0 && (format->streams[track]->codecpar->codec_id==AV_CODEC_ID_OPUS || format->streams[track]->codecpar->codec_id==AV_CODEC_ID_AAC);}
    if(ok && !prepared){const AVCodec* implementation=avcodec_find_decoder(format->streams[track]->codecpar->codec_id);codec=avcodec_alloc_context3(implementation);int params=codec?avcodec_parameters_to_context(codec,format->streams[track]->codecpar):AVERROR(ENOMEM);int opened=params>=0?avcodec_open2(codec,implementation,nullptr):params;log("youtube_audio_codec parameters_rc=%d open_rc=%d",params,opened);ok=codec && params>=0 && opened>=0;}
    if(ok && convertAudio && !prepared){AVChannelLayout stereo=AV_CHANNEL_LAYOUT_STEREO;int rc=swr_alloc_set_opts2(&resampler,&stereo,AV_SAMPLE_FMT_S16,48000,&codec->ch_layout,codec->sample_fmt,codec->sample_rate,0,nullptr);int init=rc>=0?swr_init(resampler):rc;log("youtube_audio_resampler allocate_rc=%d init_rc=%d",rc,init);ok=rc>=0 && init>=0 && (!outputAudio || (pcm->configureCapacity(8) && pcm->open()));}
    const unsigned packetBudget=capture && capture->sink?static_cast<unsigned>(std::min<uint64_t>(1048576,4096+capture->startFrame/120+capture->frames/120)):4096;
    log("youtube_audio_packet_budget packets=%u start_frame=%llu target_frames=%llu",packetBudget,(unsigned long long)(capture?capture->startFrame:0),(unsigned long long)target);
    for(unsigned i=0;ok && i<packetBudget && samples<target;++i){if(capture && capture->cancel){ok=false;break;}
        if(outputAudio){++MediaParserWaiters;pthread_mutex_lock(&MediaAudioParserMutex);--MediaParserWaiters;}
        int readRc=av_read_frame(format,packet);if(capture)capture->wireBytes=reader.transferredBytes();if(outputAudio)pthread_mutex_unlock(&MediaAudioParserMutex);if(readRc<0){log("youtube_audio_failure stage=read rc=%d retained=%llu decoded=%llu",readRc,(unsigned long long)samples,(unsigned long long)decodedSamples);ok=false;break;}
        if(packet->stream_index==track){int sent=avcodec_send_packet(codec,packet);ok=sent>=0;if(!ok)log("youtube_audio_failure stage=send rc=%d",sent);
            while(ok && samples<target){int rc=avcodec_receive_frame(codec,frame);if(rc==AVERROR(EAGAIN)||rc==AVERROR_EOF)break;if(rc<0){log("youtube_audio_failure stage=receive rc=%d",rc);ok=false;break;}decodedSamples+=frame->nb_samples;
                if(convertAudio){alignas(16) int16_t converted[16384];uint8_t* output[]={reinterpret_cast<uint8_t*>(converted)};int n=swr_convert(resampler,output,8192,const_cast<const uint8_t**>(frame->extended_data),frame->nb_samples);av_frame_unref(frame);if(n<0){ok=false;break;}
                    unsigned drop=skipRemaining>static_cast<uint64_t>(n)?static_cast<unsigned>(n):static_cast<unsigned>(skipRemaining);skipRemaining-=drop;n-=drop;unsigned kept=static_cast<unsigned>(n);if(kept>target-samples)kept=static_cast<unsigned>(target-samples);auto* data=converted+drop*2;
                    if(measureLevels)for(unsigned k=0;k<kept*2;++k){int value=data[k];unsigned absolute=static_cast<unsigned>(value<0?-value:value);if(absolute>peak)peak=absolute;if(value)++nonzero;}
                    if(kept){if(capture && capture->sink)ok=capture->sink->write(data,kept);else if(capture)memcpy(capture->samples+samples*2,data,kept*4);else ok=pcm->write(data,kept);samples+=kept;if(ok && outputAudio && !audioStarted && samples>=3072){ok=pcm->start();audioStarted=ok;}}
                }else{samples+=frame->nb_samples;av_frame_unref(frame);}
            }}av_packet_unref(packet);
    }
    ok=ok && samples>=target && (!outputAudio || audioStarted);bool audioOk=!pcm || pcm->finish(ok);ok=ok && audioOk;
    if(!prepared){swr_free(&resampler);av_frame_free(&frame);av_packet_free(&packet);avcodec_free_context(&codec);avformat_close_input(&format);if(io){av_freep(&io->buffer);avio_context_free(&io);}else av_free(bytes);}reader.cancel();reader.report();
    if(outputAudio){MediaSerializeAudioParser=previousSerialize;MediaFairAudioParser=previousFair;}
    log("youtube_audio_decode streaming_sink=%d retained_frames=%llu",capture && capture->sink,(unsigned long long)samples);
    log("youtube_audio_probe ok=%d decoded_samples=%llu retained_samples=%llu audio_output=%d start_seconds=%u levels_measured=%d peak=%u nonzero_samples=%llu",ok && reader.healthy(),(unsigned long long)decodedSamples,(unsigned long long)samples,outputAudio,outputAudio?10:0,measureLevels,peak,(unsigned long long)nonzero);return ok && reader.healthy();
}
struct PlaybackSourceCache {
    smarttube::PlaybackScreen screen{};
    YouTubeSelection entries[3];bool ready[3]{};
    bool acquire(YouTubeSelection& selection,Log log,const char* videoId,unsigned ceiling,bool& reused){
        unsigned slot=ceiling>1440?2:ceiling>1080?1:0;reused=ready[slot];
        if(reused){selection=entries[slot];return true;}
        if(!resolveYouTube(selection,log,videoId,ceiling,screen))return false;
        entries[slot]=selection;ready[slot]=true;return true;
    }
};
} // namespace pstube_native
#ifndef PSTUBE_HTTP_HOST
#include "native_jpeg.h"
#include "native_service_prepare.h"
#include "native_live_playback.h"
namespace pstube_native {
inline smarttube::LiveHlsVariant liveQuality(const YouTubeSelection& source,std::string& body,Log log){
    smarttube::Request request;request.httpGet=true;request.url=source.liveUrl;request.userAgent=source.agent;
    smarttube::LiveHlsVariant best;std::string error;body.clear();
    if(!ytFetch(request,body,log,nullptr,smarttube::LiveHlsMediaLimit,nullptr,nullptr,4))return {};
    smarttube::LiveHlsDiagnostics diagnostic;
    bool selected=smarttube::selectLiveHls(body,request.url,source.height,60,best,error,&diagnostic,"original",true);
    log("native_live_source_ladder listed_edge=%u highest_result=%s selected_edge=%u variants=%u accepted=%u",
        diagnostic.highestListedEdge,diagnostic.highestListedResult.empty()?"unknown":diagnostic.highestListedResult.c_str(),
        std::min(best.width,best.height),diagnostic.variants,diagnostic.accepted);
    if(!selected)return {};
    return best;
}
inline bool improveLiveSource(YouTubeSelection& source,std::string& chosenMaster,smarttube::LiveHlsVariant selected,Log log){
    unsigned best=std::min(selected.width,selected.height);
    if(!best)chosenMaster.clear();
    bool changed=false;
    for(unsigned profile:{smarttube::IosLiveProfile,smarttube::WebSafariProfile}){
        if(source.height<=1080 || liveHasTargetRoute(best,source.directLive,unsigned(source.height)))break;
        auto request=smarttube::anonymousPlayerRequest(source.metadata.id,profile,NativeTvVisitor,{},0,NativeLiveScreen);
        PlayerResponseStream parser;std::string ignored;
        log("native_live_manifest_compare profile=%u playlist_edge=%u direct_edge=%u advertised_edge=%u",profile,best,source.directLive.quality(),source.adaptiveLive.quality());
        if(!ytFetch(request,ignored,log,nullptr,PlayerResponseStream::WireLimit,PlayerResponseStream::write,&parser,4) || !parser.finish())continue;
        auto info=smarttube::playerInfo(parser.root);
        for(const auto& offer:parser.highOffers)log("native_live_high_offer profile=%u %s",profile,offer.c_str());
        if(info.videoId==source.metadata.id){
            retainLiveDash(source,info,request);
            considerLiveRoutes(source.adaptiveLive,source.directLive,info,request,source.height,&source.intermediateLive);
            log("native_live_sabr_offer endpoint=%d config=%d selected_itag=%u",nativeGoogleMediaOrigin(info.sabr),!info.sabrConfig.empty(),source.adaptiveLive.sabr.itag);
        }
        log("native_live_offer profile=%u status=%.32s streams=%zu live=%d offered_edge=%d adaptive_edge=%u manifest=%d",profile,info.status.c_str(),info.streams.size(),info.live,parser.offeredVideoEdge,source.adaptiveLive.quality(),!info.hls.empty());
        if(info.videoId!=source.metadata.id || !info.live || info.status!="OK" || info.hls.empty() || info.hls==source.liveUrl)continue;
        auto candidate=source;candidate.liveUrl=info.hls;candidate.agent=request.userAgent;
        candidate.liveInventoryRequest=request;
        std::string candidateMaster;auto variant=liveQuality(candidate,candidateMaster,log);
        unsigned height=std::min(variant.width,variant.height);
        log("native_live_profile_quality profile=%u best_short_edge=%u candidate_short_edge=%u",profile,best,height);
        if(smarttube::preferLiveHlsVariant(variant,selected)){selected=std::move(variant);source=std::move(candidate);chosenMaster=std::move(candidateMaster);best=height;changed=true;}
    }
    for(const auto& offer:source.liveDash){
        if((best>=unsigned(source.height) && selected.vp9) ||
           (source.directLive.quality()>=unsigned(source.height) && source.directLive.vp9 && source.directLive.fps>=60))break;
        smarttube::Request request;request.url=offer.first;request.userAgent=offer.second;request.httpGet=true;
        std::string document;LiveDashManifest manifest;
        bool fetched=ytFetch(request,document,log,nullptr,LiveDashManifest::Limit,nullptr,nullptr,4);
        bool parsed=fetched && manifest.select(document,offer.first,offer.second,source.height,source.directLive,&source.intermediateLive);
        log("native_live_dash fetched=%d parsed=%d bytes=%zu direct_edge=%u",fetched,parsed,document.size(),source.directLive.quality());
    }
    if(source.directLive.quality() && source.directLive.quality()>=source.adaptiveLive.quality())source.adaptiveLive=source.directLive;
    log("native_live_dash_offers count=%zu selected_template=%d",source.liveDash.size(),!source.adaptiveLive.dashMedia.empty());
    source.livePlaylistEdge=best;
    log("native_live_quality ceiling=%d playlist_edge=%u adaptive_edge=%u direct_edge=%u",source.height,best,source.adaptiveLive.quality(),source.directLive.quality());
    return changed;
}
inline LiveTrackInventory reloadLiveTracks(const smarttube::Request& request,const std::string& id,unsigned ceiling,
                                          Log log,std::atomic<bool>& cancelled){
    LiveTrackInventory inventory;
    smarttube::PlayerInfo info;
    int listed=0;
    {
        PlayerResponseStream parser;
        std::string unused;
        if(!ytFetch(request,unused,log,&cancelled,PlayerResponseStream::WireLimit,PlayerResponseStream::write,&parser,4) ||
           cancelled.load() || !parser.finish())return inventory;
        listed=parser.offeredVideoEdge;
        info=smarttube::playerInfo(parser.root);
    }
    inventory.matchedLive=refreshDirectLiveVideo(info,id,request.userAgent,ceiling,inventory.track,
        [&](const std::string& url,std::string& document){
            smarttube::Request manifest;manifest.httpGet=true;manifest.url=url;manifest.userAgent=request.userAgent;
            return !cancelled.load() && ytFetch(manifest,document,log,&cancelled,LiveDashManifest::Limit,nullptr,nullptr,4);
        });
    log("native_live_inventory status=%.32s matched=%d listed=%d direct=%u dash_selected=%d",info.status.c_str(),
        inventory.matchedLive,listed,inventory.track.quality(),!inventory.track.dashMedia.empty());
    return inventory;
}
struct LiveSourceLookup {
    YouTubeSelection& source;
    Log log;
    std::string master;
    bool alternate=false;

    static void* run(void* opaque){
        auto& self=*static_cast<LiveSourceLookup*>(opaque);
        auto variant=liveQuality(self.source,self.master,self.log);
        self.alternate=improveLiveSource(self.source,self.master,std::move(variant),self.log);
        return nullptr;
    }
};
}

#endif
namespace pstube_native {
inline bool probeRealYouTube(DecoderApi& api,NativePresenter& presenter,Log log,uint64_t (*clockUs)(),bool baseline=true,unsigned startHeight=2160,int64_t startPosition=130000000,int64_t* resumePosition=nullptr,const char* selectedVideoId=nullptr,bool knownLive=false){
    NativeRequestedVideoLive=knownLive;
    NativeBroadcast=smarttube::BroadcastState::Unknown;NativeHdrChanged=false;NativeHdrFailedForVideo=false;NativePlaybackCompleted=false;NativeHistoryPlaybackUrl.clear();NativeHistoryWatchUrl.clear();NativeHistoryPositionUs=0;NativeHistoryPlayedUs=0;char videoId[12];if(selectedVideoId){if(!validTestVideoId(selectedVideoId))return false;memcpy(videoId,selectedVideoId,12);}else if(!loadTestVideoId(videoId,log))return false;
    presenter.setParallelPresentation(true);presenter.setPrepareBeforeDeadline(true);presenter.setMotionReference(baseline,false);presenter.setFilteredScaling(false);
    bool ok=true;
    int64_t position=startPosition;unsigned interactiveHeight=startHeight;bool finished=false,recoveredDecode=false;PlaybackSourceCache sources;int previousSlot=-1;
#ifndef PSTUBE_HTTP_HOST
    if(knownLive)sources.screen=NativeLiveScreen;
    unsigned declinedLiveClient=0,declinedLiveHeight=0,declinedStatus=0;std::string declinedLiveVersion;
#else
    (void)knownLive;
#endif
    for(unsigned pass=baseline?0:2;pass<(baseline?26u:256u) && ok;++pass){unsigned ceiling=pass==0?1440:pass==1?2160:interactiveHeight;unsigned seconds=pass==0?10:pass==1?20:600;int64_t requested=pass<2?10000000:position;
        unsigned slot=ceiling>1440?2:ceiling>1080?1:0;YouTubeSelection selection;bool reused=false;bool resolved=sources.acquire(selection,log,videoId,ceiling,reused);
        if(!resolved && pass>=2 && !recoveredDecode && previousSlot>=0 && sources.ready[previousSlot]){slot=static_cast<unsigned>(previousSlot);selection=sources.entries[slot];resolved=true;interactiveHeight=slot==2?2160:slot==1?1440:1080;log("youtube_quality_recovery keep_previous=1 requested_height=%u retained_height=%d",ceiling,selection.height);}
        const bool liveManifest=resolved && !selection.liveUrl.empty();
        log("youtube_resolution_stage pass=%u id=%.11s requested_height=%u resolved=%d route=%s cached=%d selected_track_height=%d fps=%d seconds=%u",pass,videoId,ceiling,resolved,!resolved?"unavailable":liveManifest?"live_manifest":"seekable",reused,liveManifest?0:selection.height,selection.fps,seconds);
        if(!resolved){log("youtube_start_failed stage=player_response height=%u",ceiling);ok=false;break;}
        NativeBroadcast=smarttube::BroadcastState::Unknown;
        if(baseline && selection.height!=static_cast<int>(ceiling)){log("youtube_resolution_unavailable requested_height=%u no_silent_fallback=1",ceiling);ok=false;break;}
        log("youtube_seek_session pass=%u requested_us=%lld duration_seconds=%u direction=%s fresh_session=1",pass,(long long)requested,seconds,pass>=2?"free_control":"baseline");
        if(!pass)ok=probeYouTubeAudio(selection,log,clockUs,true);
        #ifndef PSTUBE_HTTP_HOST
        if(!baseline){updateNativeStoryboard(selection);if(selection.liveUrl.empty())prepareNativeServices(api,selection,log,requested);}
#endif
#ifndef PSTUBE_HTTP_HOST
        if(!selection.liveUrl.empty()){sources.screen=NativeLiveScreen;
            NativeLiveRequestedCeiling=ceiling;
            log("native_live_request_screen width=%u height=%u ceiling=%u known_live=%d",NativeLiveScreen.width,NativeLiveScreen.height,ceiling,knownLive);
            int liveAction=0;auto original=selection;
            LiveSourceLookup lookup{selection,log,{}};
            pthread_t reader{};
            const auto* attributes=nativeWorkerAttributes.get();
            uint64_t lookupStart=clockUs();
            bool parallel=!baseline && attributes && pthread_create(&reader,attributes,LiveSourceLookup::run,&lookup)==0;
            if(!baseline)prepareNativeServices(api,original,log,requested);
            uint64_t metadataDone=clockUs();
            if(parallel)pthread_join(reader,nullptr);
            else LiveSourceLookup::run(&lookup);
            auto chosenMaster=std::move(lookup.master);
            bool alternate=lookup.alternate;
            log("native_live_source_prepared parallel=%d total_ms=%llu wait_after_metadata_ms=%llu playlist_edge=%u",
                parallel,(unsigned long long)((clockUs()-lookupStart)/1000),
                (unsigned long long)((clockUs()-metadataDone)/1000),selection.livePlaylistEdge);
            const std::string chosenOrigin=selection.liveUrl;
            NativeLiveOfferedHeight=std::max(selection.livePlaylistEdge,selection.adaptiveLive.quality());
            NativeLiveVerificationHeight=0;NativeLiveOfferStatus=0;
            LiveRecovery recovery;int64_t totalWatched=0;
            bool refreshedQuality=false;
            LiveTrackRecheck recheck(selection.liveInventoryRequest,selection.metadata.id,reloadLiveTracks,log);
            auto play=[&](const YouTubeSelection& source,const std::string* master=nullptr,bool* adaptive=nullptr){
                bool result,interrupted;
                do{
                    std::string upgraded;
                    result=playNativeLive(api,presenter,source,log,clockUs,liveAction,master,adaptive,&interrupted,nullptr,
                        refreshedQuality?nullptr:&upgraded,&NativeLiveRequestedCeiling,false,&recheck);
                    totalWatched+=NativeLiveWatchedUs;
                    YouTubeSelection directUpgrade;
                    const YouTubeSelection* activeSource=&source;
                    while(result && !liveAction && !recheck.upgrade.url.empty()){
                        auto next=*activeSource;
                        next.adaptiveLive=std::move(recheck.upgrade);
                        recheck.upgrade={};
                        next.height=NativeLiveRequestedCeiling;
                        NativeLiveOfferedHeight=std::max(NativeLiveOfferedHeight,next.adaptiveLive.quality());
                        result=playNativeLive(api,presenter,next,log,clockUs,liveAction,master,nullptr,&interrupted,nullptr,&upgraded,&NativeLiveRequestedCeiling,false,&recheck);
                        totalWatched+=NativeLiveWatchedUs;
                        if(!result && !liveAction){
                            recheck.stopChecking();
                            log("native_live_track_recheck restore_previous=1 direct_edge=%u",activeSource->adaptiveLive.quality());
                            result=playNativeLive(api,presenter,*activeSource,log,clockUs,liveAction,master,nullptr,&interrupted,nullptr,&upgraded,&NativeLiveRequestedCeiling);
                            totalWatched+=NativeLiveWatchedUs;
                            break;
                        }
                        directUpgrade=std::move(next);
                        activeSource=&directUpgrade;
                    }
                    if(result && !liveAction && !upgraded.empty()){
                        refreshedQuality=true;
                        auto playlistSource=*activeSource;
                        playlistSource.adaptiveLive={};
                        result=playLiveUpgrades(master,std::move(upgraded),liveAction,
                            [&](const std::string* active,std::string* next,bool restore){
                                if(restore)log("native_live_master_refresh restore_previous=1");
                                playlistSource.height=NativeLiveRequestedCeiling;
                                // The original stream may use numbered video with HLS audio.
                                // Its HLS master alone cannot restore that video track.
                                auto& resumeSource=restore && active==master?*activeSource:playlistSource;
                                bool played=playNativeLive(api,presenter,resumeSource,log,clockUs,liveAction,active,nullptr,&interrupted,nullptr,next,&NativeLiveRequestedCeiling);
                                totalWatched+=NativeLiveWatchedUs;
                                return played;
                            });
                    }
                    if(result || (source.adaptiveLive.sabr.itag && !NativeLiveWatchedUs) || !recovery.retry(interrupted,liveAction,NativeLiveWatchedUs))break;
                    log("native_live_restart reason=transport_or_timeline attempt=%u height=%d",recovery.shortRetries,source.height);
                }while(true);
                return result;
            };
            if(selection.adaptiveLive.sabr.itag && declinedLiveHeight!=0 && selection.adaptiveLive.sabr.client==declinedLiveClient && selection.adaptiveLive.sabr.version==declinedLiveVersion){
                log("native_live_quality_skip reason=verification_same_session itag=%u",selection.adaptiveLive.sabr.itag);
                NativeLiveVerificationHeight=declinedLiveHeight;NativeLiveOfferStatus=declinedStatus;
                selection.awaitingLiveHeight=original.awaitingLiveHeight=declinedLiveHeight;
                selection.adaptiveLive=selection.directLive;
                original.adaptiveLive=original.directLive;
            }
            bool triedAdaptive=false;ok=play(selection,&chosenMaster,&triedAdaptive);
            if(!ok && triedAdaptive && selection.adaptiveLive.sabr.itag && NativeLiveVerificationStatus>=2){
                NativeLiveVerificationHeight=selection.adaptiveLive.quality();
                declinedLiveHeight=selection.adaptiveLive.quality();
                selection.awaitingLiveHeight=original.awaitingLiveHeight=declinedLiveHeight;
                NativeLiveOfferStatus=declinedStatus=NativeLiveVerificationStatus;
                declinedLiveClient=selection.adaptiveLive.sabr.client;
                declinedLiveVersion=selection.adaptiveLive.sabr.version;
                NativeFeatureStatus.clear();
                original.adaptiveLive=original.directLive;
            }
            if(!ok && liveAction==0 && triedAdaptive && selection.adaptiveLive.sabr.itag &&
               selection.livePlaylistEdge && selection.directLive.quality()>=selection.livePlaylistEdge){
                log("native_live_retry_direct sabr_height=%u direct_height=%u",selection.adaptiveLive.height,selection.directLive.height);
                selection.adaptiveLive=selection.directLive;
                triedAdaptive=false;
                ok=play(selection,&chosenMaster,&triedAdaptive);
            }
            if(!ok && !liveAction && triedAdaptive && selection.adaptiveLive.quality()>1440 &&
               selection.intermediateLive.quality()>selection.livePlaylistEdge &&
               selection.intermediateLive.quality()<=NativeLiveRequestedCeiling){
                selection.adaptiveLive=selection.intermediateLive;
                log("native_live_retry_intermediate direct_height=%u playlist_height=%u",selection.adaptiveLive.quality(),selection.livePlaylistEdge);
                ok=play(selection,&chosenMaster,&triedAdaptive);
            }
            if(!ok && liveAction==0 && triedAdaptive){
                log("native_live_adaptive_retry playlist_video=1");
                selection.adaptiveLive={};original.adaptiveLive={};
                ok=play(selection,&chosenMaster);
            }
            if(!ok && liveAction==0 && alternate){selection=std::move(original);ok=play(selection);}
            if(!ok && liveAction==0 && NativeSelectedLiveHeight>1080){
                auto fallback=selection;
                fallback.adaptiveLive={};
                // Use the manifest paired with this source. An alternate origin
                // may have failed and handed playback back to the original.
                std::string freshMaster;
                const std::string* master=&chosenMaster;
                if(chosenOrigin!=selection.liveUrl || chosenMaster.empty()){
                    liveQuality(fallback,freshMaster,log);
                    master=&freshMaster;
                }
                refreshedQuality=true;
                ok=playLowerLiveHls(*master,fallback.liveUrl,NativeSelectedLiveHeight,liveAction,
                    [&](unsigned previous,unsigned edge,const smarttube::LiveHlsVariant& candidate){
                        fallback.height=int(edge);
                        log("native_live_reconnect previous=%u next=%u codec=%s",previous,edge,
                            candidate.vp9?"vp9":candidate.hevc?"hevc":"avc");
                        return play(fallback,master);
                    });
            }
            interactiveHeight=NativeLiveRequestedCeiling;
            NativeLiveWatchedUs=totalWatched;
            if(NativeLiveWatchedUs>0){
                NativeHistoryPositionUs=NativeLivePositionUs;NativeHistoryPlayedUs=NativeLiveWatchedUs;
                NativeHistoryStartUs=std::max<int64_t>(0,NativeLivePositionUs-NativeLiveWatchedUs);
            }
            if(resumePosition)*resumePosition=0;
            if(ok && liveAction==6 && NativeFeatureHandler){int outcome=NativeFeatureHandler(NativeFeatureContext,NativeFeatureDestination);NativeFeatureDestination=0;if(outcome<0){ok=false;break;}if(outcome==1){finished=true;break;}continue;}
            if(ok && liveAction==4){if(NativeQualityDestination)interactiveHeight=NativeQualityDestination;NativeQualityDestination=0;continue;}finished=ok;break;}
#endif
        NativePacketArena arena(api,log);if(ok && pass)ok=arena.open();
#ifndef PSTUBE_HTTP_HOST
        updateNativeStoryboard(selection);presenter.configurePlayerUi(pass>=2,requested,selection.height,selection.fps,seconds);
#endif
        bool stopped=false,retryLower=false,mediaEnded=false;int64_t restart=-1,lastPresented=-1;int action=0;
        if(ok)ok=probeMovingYouTubeVideo(api,presenter,selection,log,clockUs,requested,true,seconds,true,true,0,true,false,pass==1,0,true,true,0,&stopped,false,pass>=2,&restart,&action,&lastPresented,&retryLower,nullptr,&mediaEnded);
        bool arenaClosed=!pass || arena.close();ok=arenaClosed && ok;
        if(resumePosition && lastPresented>=0)*resumePosition=mediaEnded?0:lastPresented;
#ifndef PSTUBE_HTTP_HOST
        if(ok && mediaEnded)NativePlaybackCompleted=true;
#endif
        if(pass>=2 && !ok && selection.hdr10 && !NativeHdrFailedForVideo && NativeHdrEligible && arenaClosed){
            NativeHdrFailedForVideo=true;for(auto& ready:sources.ready)ready=false;previousSlot=-1;position=lastPresented>=0?lastPresented:requested;ok=true;log("native_hdr_retry_sdr=1");continue;
        }
        if(pass>=2 && !ok && retryLower && arenaClosed && selection.height>1440 && !recoveredDecode){recoveredDecode=true;position=lastPresented>=0?lastPresented:requested;interactiveHeight=1440;ok=true;log("youtube_decode_recovery requested_height=1440 resume_us=%lld failed_height=%d cleanup_complete=1 retry=1",(long long)position,selection.height);continue;}
        if(ok)previousSlot=static_cast<int>(slot);
        if(pass>=2){
            log("youtube_interactive_session pass=%u action=%d stopped=%d restart_us=%lld height=%u ok=%d",pass,action,stopped,(long long)restart,ceiling,ok);
            if(ok && !stopped && !mediaEnded && lastPresented>=0 && pass+1<(baseline?26u:256u)){position=lastPresented+1000000/std::max(1,selection.fps);log("youtube_window_continue next_us=%lld memory_reused=0 bounded_window=1",(long long)position);continue;}
            if(ok && (!stopped || action==1)){finished=true;break;}
            #ifndef PSTUBE_HTTP_HOST
            if(ok && action==6 && NativeFeatureHandler){int outcome=NativeFeatureHandler(NativeFeatureContext,NativeFeatureDestination);NativeFeatureDestination=0;if(outcome<0){ok=false;break;}if(outcome==1){finished=true;break;}}
#endif
            ok=ok && action>=2 && action<=6 && action!=5 && restart>=0;
            if(ok){position=restart;if(action==4 && NativeHdrChanged){NativeHdrChanged=false;NativeHdrFailedForVideo=false;for(auto& cached:sources.ready)cached=false;previousSlot=-1;}else if(action==4){interactiveHeight=NativeQualityDestination?NativeQualityDestination:slot==2?1440:slot==1?2160:1440;NativeQualityDestination=0;}}
            if(pass==25 && ok){log("youtube_interactive_session_limit reached=1 clean_exit=1");finished=true;}
        }
        if(ok && pass==1){
#ifdef PSTUBE_HTTP_HOST
            const char* prefix="/tmp/";
#else
            const char* prefix="/data/";
#endif
            char from[128],to[128];for(const char* suffix:{"source.ivf","pictures.bin"}){snprintf(from,sizeof(from),"%spstube-react-native-v200-%s",prefix,suffix);snprintf(to,sizeof(to),"%spstube-react-native-v200-first-%s",prefix,suffix);int rc=rename(from,to);log("youtube_repeat_audit_preserved rc=%d file=%s",rc,suffix);if(rc)ok=false;}
        }
        log("youtube_resolution_stage_result pass=%u height=%d fps=%d ok=%d",pass,selection.height,selection.fps,ok);
    }
    ok=ok && finished;
#ifndef PSTUBE_HTTP_HOST
    presenter.configurePlayerUi(false,0,0,0,0);
#endif
    presenter.setMotionReference(false,false);presenter.setPrepareBeforeDeadline(false);
    log("youtube_native_milestone_result ok=%d",ok);return ok;
}
}
