#pragma once
#include "native_worker_attributes.h"
#include "player_response_stream.h"
#include "catalog_stream.h"
#include "history_tv_config.h"
#ifdef PSTUBE_NATIVE_HTTPS
#include <openssl/rand.h>
#endif
#include "../../src/player_features.h"
#include "../../src/shared/tv_oauth.h"
namespace pstube_native {
inline bool nativeHistoryUrl(const std::string& url,const char* kind){return url.size()<=8192 && (url.rfind(std::string("https://www.youtube.com/api/stats/")+kind+"?",0)==0 || url.rfind(std::string("https://s.youtube.com/api/stats/")+kind+"?",0)==0) && url.find_first_of("\r\n#")==std::string::npos;}
// Preserve already-encoded server tokens; never decode/re-encode signed values.
inline std::string historyQueryValue(const std::string& url,const char* key){auto q=url.find('?');if(q==std::string::npos)return {};std::string name=std::string(key)+"=";for(size_t at=q+1;at<url.size();){size_t end=url.find('&',at);if(end==std::string::npos)end=url.size();if(url.compare(at,name.size(),name)==0)return url.substr(at+name.size(),end-at-name.size());at=end+1;}return {};}
inline std::string canonicalHistoryUrl(const std::string& tracking,const char* kind,const std::string& id,
                                       const std::string& nonce,const std::string& length,const std::string& start,
                                       const std::string& end,bool complete=false){
    if(!nativeHistoryUrl(tracking,"watchtime") || id.size()!=11 ||
       id.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_-")!=std::string::npos)return {};
    auto ei=historyQueryValue(tracking,"ei"),vm=historyQueryValue(tracking,"vm"),of=historyQueryValue(tracking,"of");
    if(ei.empty() || vm.empty() || of.empty())return {};
    bool progress=!strcmp(kind,"watchtime");
    std::string url=std::string("https://www.youtube.com/api/stats/")+kind+"?ns=yt&ver=2&docid="+id+
        "&cpn="+nonce+"&ei="+ei+"&vm="+vm+"&of="+of;
    if(complete)url+="&final=1";
    else if(length!="0.000")url+="&len="+length;
    if(progress || !complete)url+="&cmt="+(progress?end:start);
    if(progress)url+="&st="+start+"&et="+end;
    return url;
}
// Runs only after playback releases the decoder; no network or heap activity in
// the frame loop. Uses authenticated, server-issued tracking URLs, never IDs guessed locally.
class NativeWatchHistory {
    Log log;pthread_t worker{};bool started=false;std::atomic<bool> cancel{false};std::string playback,watch,token,position,videoId,nonceText,lengthText,startText,visitor,trackingClient,trackingVersion,trackingAgent;
    static void* entry(void* p){static_cast<NativeWatchHistory*>(p)->work();return nullptr;}
    bool complete=false;unsigned tvTimestamp=0;std::string tvVersion;
    void loadTvConfig(){
        if(tvTimestamp || cancel.load())return;
        smarttube::Request request;request.httpGet=true;request.url="https://www.youtube.com/tv";
        request.userAgent=smarttube::tvUserAgent(0);request.accept="text/html";
        HistoryTvConfig config;std::string unused;
        if(!ytFetch(request,unused,log,&cancel,8u*1024*1024,HistoryTvConfig::write,&config,4))return;
        tvVersion=config.version;
        if(!config.timestamp && !config.script.empty() && !cancel.load()){
            request.url="https://www.youtube.com"+config.script;request.accept="*/*";config.tail.clear();config.received=0;
            if(!ytFetch(request,unused,log,&cancel,8u*1024*1024,HistoryTvConfig::write,&config,5))return;
        }
        tvTimestamp=config.timestamp;log("native_history_tv_config timestamp=%d version=%d",tvTimestamp!=0,!tvVersion.empty());
    }
    int recentRank(CURLSH* session){
        auto check=smarttube::featureRequest("browse","\"browseId\":\"FEhistory\"","Bearer "+token);
        check.userAgent=smarttube::tvUserAgent(0);check.visitorData=visitor;
        std::string unused;CatalogStream parser(nullptr,80);
        if(!ytFetch(check,unused,log,&cancel,CatalogStream::WireLimit,CatalogStream::write,&parser,5,session) || !parser.finish())return -1;
        int rank=0;for(const auto& item:parser.videos){++rank;if(item.id==videoId)return rank;}
        return 0;
    }
    void work(){
        struct Session {
            CURLSH* handle=curl_share_init();
            ~Session(){if(handle)curl_share_cleanup(handle);}
        } session;
        if(!session.handle || curl_share_setopt(session.handle,CURLSHOPT_SHARE,CURL_LOCK_DATA_COOKIE)!=CURLSHE_OK){
            log("native_watch_history session_unavailable=1");return;
        }

        { // Prefer account-issued tracking over anonymous playback-client tracking.
            loadTvConfig();
            const unsigned profiles[]={2,0,0};unsigned attempt=0;
            bool accountBound=false;
            smarttube::Request issuer;
            for(unsigned profile:profiles){
                if(cancel.load())break;
                bool reel=++attempt==3;
                auto request=smarttube::anonymousPlayerRequest(videoId,profile,{});
                if(profile==0 && !tvVersion.empty()){
                    size_t at=request.body.find(smarttube::quoteJson(request.clientVersion));
                    if(at!=std::string::npos){request.body.replace(at,request.clientVersion.size()+2,smarttube::quoteJson(tvVersion));request.clientVersion=tvVersion;}
                }
                request.authorization="Bearer "+token;
                // Reel wraps only the video fields. The context belongs to the outer request.
                if(reel){
                    request.url="https://youtubei.googleapis.com/youtubei/v1/reel/reel_item_watch";
                    auto at=request.body.find(",\"videoId\":");if(at==std::string::npos)continue;
                    request.body.insert(at+1,"\"playerRequest\":{");
                }
                request.body.pop_back();
                request.body+=",\"cpn\":"+smarttube::quoteJson(nonceText)+",\"contentCheckOk\":true,\"racyCheckOk\":true";
                if(reel)request.body+='}';
                request.body+=",\"playbackContext\":{\"contentPlaybackContext\":{\"html5Preference\":\"HTML5_PREF_WANTS\""+
                    (tvTimestamp?",\"signatureTimestamp\":"+std::to_string(tvTimestamp):std::string())+"},"+
                    "\"devicePlaybackCapabilities\":{\"supportsVp9Encoding\":true}}}";
                PlayerResponseStream parser(reel);std::string unused;
                bool fetched=ytFetch(request,unused,log,&cancel,PlayerResponseStream::WireLimit,PlayerResponseStream::write,&parser,4,session.handle) && parser.finish();
                std::string accountRecord,accountProgress;if(fetched)if(auto* tracking=parser.root.get("playbackTracking")){if(auto* item=tracking->get("videostatsPlaybackUrl"))accountRecord=item->string("baseUrl");if(auto* item=tracking->get("videostatsWatchtimeUrl"))accountProgress=item->string("baseUrl");}
                if(accountRecord.empty())accountRecord=canonicalHistoryUrl(accountProgress,"playback",videoId,nonceText,lengthText,startText,position);
                const auto* details=parser.root.get("videoDetails");
                bool matching=details?details->string("videoId")==videoId:!reel;
                auto* ctx=parser.root.get("responseContext");auto* flag=ctx?ctx->get("loggedOut"):nullptr;
                bool ready=matching && !(flag && flag->text=="true") && !canonicalHistoryUrl(accountProgress,"playback",videoId,nonceText,lengthText,startText,position).empty();
                auto* status=parser.root.get("playabilityStatus");
                log("native_watch_history_tracking_fetch profile=%u fetched=%d reel=%d record=%d progress=%d status=%.32s account_tracking_ready=%d",profile,fetched,reel,!accountRecord.empty(),!accountProgress.empty(),status?status->string("status").c_str():"missing",ready);
                if(ready){if(auto* context=parser.root.get("responseContext"))request.visitorData=context->string("visitorData");playback=std::move(accountRecord);watch=std::move(accountProgress);issuer=std::move(request);accountBound=true;break;}
            }
            if(!accountBound){log("native_watch_history skipped_missing_account_session=1");return;}
            trackingClient=issuer.clientNumber;trackingVersion=issuer.clientVersion;trackingAgent=issuer.userAgent;visitor=issuer.visitorData;
        }
        if(cancel.load())return;
        // Both events use the SAME account-bound tracking tuple issued in the watch-time response.
        // The player can supply a different set of parameters for the playback statistics URL.
        playback=canonicalHistoryUrl(watch,"playback",videoId,nonceText,lengthText,startText,position,complete);
        watch=canonicalHistoryUrl(watch,"watchtime",videoId,nonceText,lengthText,startText,position,complete);
        if(playback.empty() || watch.empty())return;
        int before=recentRank(session.handle);
        if(cancel.load())return;
        smarttube::Request request;request.httpGet=true;request.authorization="Bearer "+token;request.userAgent=trackingAgent;request.clientNumber=trackingClient;request.clientVersion=trackingVersion;request.visitorData=visitor;std::string ignored;
        request.url=playback;bool created=ytFetch(request,ignored,log,&cancel,65536,nullptr,nullptr,6,session.handle);ignored.clear();bool updated=false;
        if(created && !cancel.load()){request.url=watch;updated=ytFetch(request,ignored,log,&cancel,65536,nullptr,nullptr,6,session.handle);}log("native_watch_history record_transport_ok=%d progress_transport_ok=%d server_visibility_unconfirmed=1",created,updated);
        if(created && updated && !cancel.load()){
            int after=recentRank(session.handle);
            log("native_watch_history_readback previous_rank=%d current_rank=%d newly_visible=%d complete=%d",before,after,before==0 && after>0,complete);
        }
}
public:
    explicit NativeWatchHistory(Log trace):log(trace){}
    void finish(){if(started){pthread_join(worker,nullptr);started=false;}playback.clear();watch.clear();token.clear();}
    bool start(const std::string& record,const std::string& progress,const std::string& access,int64_t positionUs,int64_t playedUs,const std::string& id="",int64_t durationUs=0,int64_t segmentStartUs=-1,const std::string& visitorData="",bool reachedEnd=false){finish();complete=reachedEnd && durationUs>0;bool ready=nativeHistoryUrl(record,"playback") && nativeHistoryUrl(progress,"watchtime");bool canFetch=id.size()==11 && id.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_-")==std::string::npos;if(access.empty() || playedUs<3000000 || positionUs<0 || (!ready && !canFetch)){log("native_watch_history queued=0 authenticated=%d played_ms=%lld tracking_available=%d",!access.empty(),(long long)(playedUs/1000),nativeHistoryUrl(record,"playback") && nativeHistoryUrl(progress,"watchtime"));return false;}
        char stamp[40];snprintf(stamp,sizeof(stamp),"%lld.%03lld",(long long)(positionUs/1000000),(long long)((positionUs/1000)%1000));position=stamp;char duration[40],start[40];durationUs=std::max<int64_t>(0,durationUs);segmentStartUs=std::clamp<int64_t>(segmentStartUs<0?positionUs:segmentStartUs,0,positionUs);snprintf(duration,sizeof(duration),"%lld.%03lld",(long long)(durationUs/1000000),(long long)((durationUs/1000)%1000));snprintf(start,sizeof(start),"%lld.%03lld",(long long)(segmentStartUs/1000000),(long long)((segmentStartUs/1000)%1000));lengthText=duration;startText=start;visitor=visitorData;token=access;playback=record;watch=progress;videoId=id;cancel=false;
        unsigned char random[16];
#ifdef PSTUBE_NATIVE_HTTPS
        if(RAND_bytes(random,sizeof(random))!=1){log("native_watch_history nonce_generation_failed=1");token.clear();return false;}
#else
        arc4random_buf(random,sizeof(random));
#endif
        static constexpr char alphabet[]="ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";
        nonceText.resize(16);for(size_t i=0;i<16;++i)nonceText[i]=alphabet[random[i]&63];
        if(complete){position=lengthText;startText=lengthText;}

        const auto* attr=nativeWorkerAttributes.get();int rc=attr?pthread_create(&worker,attr,entry,this):ENOMEM;started=!rc;log("native_watch_history queued=%d",started);return started;}
    ~NativeWatchHistory(){cancel=true;finish();}
};
}
