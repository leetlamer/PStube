#pragma once
#include "../../src/shared/app_storage.h"
#include "../../src/shared/core.h"
#include "video_packet_stream.h"
#include "seek_bounds.h"
#include "seek_cursor.h"
#include "../../src/seek_preview.h"
#include <memory>
#include <mutex>
#include <utility>
#include "feature_stream.h"
#include "player_response_stream.h"
#include "native_service_state.h"
#include "native_prepared_audio.h"
#include "native_transport_retry.h"
#include "native_hdr10.h"
#include "live_adaptive.h"
#include "live_dash.h"
namespace pstube_native {
inline size_t ytDocument(char* bytes,size_t size,size_t n,void* opaque){auto& body=*static_cast<std::string*>(opaque);if(size && n>SIZE_MAX/size)return 0;size_t count=size*n;if(count>1024u*1024-body.size())return 0;body.append(bytes,count);return count;}
struct YtDocumentBuffer {std::string& body;size_t limit;bool exceeded=false;Log trace=nullptr;size_t nextMilestone=1024u*1024;};
inline size_t ytBoundedDocument(char* bytes,size_t size,size_t n,void* opaque){auto& buffer=*static_cast<YtDocumentBuffer*>(opaque);if(size && n>SIZE_MAX/size){buffer.exceeded=true;return 0;}size_t count=size*n;if(buffer.body.size()>buffer.limit || count>buffer.limit-buffer.body.size()){buffer.exceeded=true;return 0;}size_t needed=buffer.body.size()+count;bool growth=needed>buffer.body.capacity();if(buffer.trace && (growth || buffer.body.empty()))buffer.trace("catalog_fetch_append_begin bytes=%zu chunk=%zu capacity=%zu growth=%d",buffer.body.size(),count,buffer.body.capacity(),growth);
    buffer.body.append(bytes,count);if(buffer.trace && (growth || buffer.body.size()>=buffer.nextMilestone)){buffer.trace("catalog_fetch_append_end bytes=%zu capacity=%zu",buffer.body.size(),buffer.body.capacity());while(buffer.nextMilestone<=buffer.body.size())buffer.nextMilestone+=1024u*1024;}return count;}
inline bool ytFetch(const smarttube::Request& request,std::string& body,Log log,std::atomic<bool>* cancel=nullptr,size_t responseLimit=1024u*1024,curl_write_callback streamedWrite=nullptr,void* streamedContext=nullptr,long timeoutSeconds=25,CURLSH* accountSession=nullptr,CURL* liveConnection=nullptr,bool playlist=false,LiveSegmentHeader* sequenceHeader=nullptr,bool* refreshSegment=nullptr,long* responseStatus=nullptr,bool* retryInventory=nullptr,CURL* playerConnection=nullptr){if(retryInventory)*retryInventory=false;if(responseStatus)*responseStatus=0;if(refreshSegment)*refreshSegment=false;if(!responseLimit || responseLimit>16u*1024*1024 || body.size()>responseLimit)return false;NativeStreamWrite stream{streamedWrite,streamedContext};YtDocumentBuffer response{body,responseLimit};bool diagnostic=!liveConnection && responseLimit>1024u*1024;response.trace=diagnostic?log:nullptr;if(diagnostic)log("catalog_fetch_stage stage=curl_init_begin compression=0 limit=%zu",responseLimit);if(playerConnection && (accountSession || liveConnection || !request.authorization.empty() || request.httpGet))return false;
    CURL* curl=playerConnection?playerConnection:liveConnection?liveConnection:curl_easy_init();if(diagnostic)log("catalog_fetch_stage stage=curl_init_end ok=%d",curl!=nullptr);if(!curl){if(retryInventory)*retryInventory=!(cancel && cancel->load());return false;}auto release=[&](){if(playerConnection || liveConnection)curl_easy_reset(curl);else curl_easy_cleanup(curl);};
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
    const CURLcode urlSetup=curl_easy_setopt(curl,CURLOPT_URL,request.url.c_str());
    if(urlSetup!=CURLE_OK){
        if(retryInventory)*retryInventory=retryLiveInventory(urlSetup,0,0,0,cancel && cancel->load());
        log("youtube_url_setup_failed curl=%d",int(urlSetup));
        curl_slist_free_all(headers);release();return false;
    }
    if(request.httpGet && request.url.rfind("https://www.youtube.com/api/stats/",0)==0)curl_easy_setopt(curl,CURLOPT_REFERER,"https://www.youtube.com/tv");curl_easy_setopt(curl,CURLOPT_USERAGENT,request.userAgent.c_str());curl_easy_setopt(curl,CURLOPT_HTTPHEADER,headers);
    if(request.httpGet && streamedWrite)curl_easy_setopt(curl,CURLOPT_FAILONERROR,1L);
    if(!request.httpGet){curl_easy_setopt(curl,CURLOPT_POSTFIELDS,request.body.c_str());curl_easy_setopt(curl,CURLOPT_POSTFIELDSIZE_LARGE,static_cast<curl_off_t>(request.body.size()));}
    const bool youtubeOrigin=request.url.rfind("https://www.youtube.com/",0)==0 || request.url.rfind("https://youtubei.googleapis.com/",0)==0 || request.url.rfind("https://s.youtube.com/",0)==0;
    const bool googleMedia=nativeGoogleMediaOrigin(request.url);
    CURLcode trust=youtubeOrigin || googleMedia?nativeAccountTrust(curl):nativeAccountFullTrust(curl);
#ifdef PSTUBE_PREPARED_TRUST
    if(trust==CURLE_OK && mediaGet && googleMedia && NativeFullTrustStore)
        trust=nativeUsePreparedStore(curl,NativeFullTrustStore);
#endif
    if(trust!=CURLE_OK){if(liveConnection)log("native_live_http_setup_failed stage=trust curl=%d",int(trust));curl_slist_free_all(headers);release();return false;}
    curl_easy_setopt(curl,CURLOPT_SSL_VERIFYPEER,1L);curl_easy_setopt(curl,CURLOPT_SSL_VERIFYHOST,2L);
    curl_easy_setopt(curl,CURLOPT_PROTOCOLS_STR,"https");curl_easy_setopt(curl,CURLOPT_FOLLOWLOCATION,request.httpGet && request.authorization.empty() && !accountSession && !sequenceHeader?1L:0L);curl_easy_setopt(curl,CURLOPT_MAXREDIRS,3L);curl_easy_setopt(curl,CURLOPT_REDIR_PROTOCOLS_STR,"https");curl_easy_setopt(curl,CURLOPT_PROXY,"");curl_easy_setopt(curl,CURLOPT_NOSIGNAL,1L);
    curl_easy_setopt(curl,CURLOPT_CONNECTTIMEOUT,std::min(10L,std::max(1L,timeoutSeconds)));curl_easy_setopt(curl,CURLOPT_TIMEOUT,std::max(1L,timeoutSeconds));curl_easy_setopt(curl,CURLOPT_WRITEFUNCTION,streamedWrite?NativeStreamWrite::write:ytBoundedDocument);curl_easy_setopt(curl,CURLOPT_WRITEDATA,streamedWrite?static_cast<void*>(&stream):static_cast<void*>(&response));
    if(cancel){curl_easy_setopt(curl,CURLOPT_NOPROGRESS,0L);curl_easy_setopt(curl,CURLOPT_XFERINFODATA,cancel);curl_easy_setopt(curl,CURLOPT_XFERINFOFUNCTION,+[](void* opaque,curl_off_t,curl_off_t,curl_off_t,curl_off_t)->int{return static_cast<std::atomic<bool>*>(opaque)->load()?1:0;});}
    if(diagnostic)log("catalog_fetch_stage stage=perform_begin compression=0");
    CURLcode route=nativeNetwork(curl);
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
    if(retryInventory){
        long connects=-1;curl_easy_getinfo(curl,CURLINFO_NUM_CONNECTS,&connects);
        log("native_live_inventory_connection retained=%d new_connections=%ld",playerConnection!=nullptr,connects);
        *retryInventory=retryLiveInventory(rc,status,stream.accepted,verify,cancel && cancel->load());
        if(rc!=CURLE_OK || status!=200)
            log("native_live_inventory_http curl=%d http=%ld verify=%ld received=%zu retryable=%d",int(rc),status,verify,stream.accepted,*retryInventory);
    }
    if(responseStatus)*responseStatus=status;
    if(refreshSegment && liveConnection && mediaGet && streamedWrite && route==CURLE_OK)
        *refreshSegment=canRefreshLiveSegment(rc,status,stream.accepted,cancel && cancel->load());
    curl_slist_free_all(headers);release();if(!liveConnection)log("youtube_api curl_rc=%d http_status=%ld tls_verify=%ld bytes=%zu response_limit=%zu oversized=%d",static_cast<int>(rc),status,verify,body.size(),responseLimit,response.exceeded);return rc==CURLE_OK && (status==200 || (status==204 && request.httpGet && (request.url.rfind("https://www.youtube.com/api/stats/",0)==0 || request.url.rfind("https://s.youtube.com/api/stats/",0)==0))) && verify==0;
}
// Only the successful playback source retains its easy handle. Reset releases request
// options after each transfer but preserves libcurl's verified connection cache.
inline bool fetchPlayerInventory(const smarttube::Request& request,PlayerResponseStream& parser,Log log,long timeout,
                                 CURL* connection,std::atomic<bool>* cancel=nullptr,bool* retry=nullptr){
    std::string unused;
    return ytFetch(request,unused,log,cancel,PlayerResponseStream::WireLimit,PlayerResponseStream::write,&parser,timeout,
                   nullptr,nullptr,false,nullptr,nullptr,nullptr,retry,connection);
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
} // namespace pstube_native
#include "playback_source_cache.h"
#include "next_video_preparation.h"
#include "opening_sponsor.h"
#include "vod_adaptation.h"
namespace pstube_native {
inline bool loadTestVideoId(char (&id)[12],Log log){
    memcpy(id,"aqz-KE-bpKQ",12);
    FILE* file=appStorage::readFile(PSTUBE_SETTINGS "/pstube-react-native-video-id.txt");
    if(!file){log("youtube_test_source id=%s configured=0",id);return true;}
    char bytes[32]{};size_t n=fread(bytes,1,sizeof(bytes),file);bool ok=!ferror(file) && feof(file);fclose(file);
    while(n && (bytes[n-1]=='\n' || bytes[n-1]=='\r'))--n;
    ok=ok && n==11;if(ok){bytes[n]=0;ok=validTestVideoId(bytes);}
    if(!ok){log("youtube_test_source invalid_config=1");return false;}
    memcpy(id,bytes,11);id[11]=0;log("youtube_test_source id=%s configured=1",id);return true;
}
} // namespace pstube_native

#include "vod_sabr_input.h"
namespace pstube_native {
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
struct YouTubePcmCapture {int16_t* samples=nullptr;uint64_t frames=0,startFrame=0;MediaPcm* sink=nullptr;std::atomic<bool> cancel{false};std::atomic<uint64_t> wireBytes{0};HttpRangeReader* preparedReader=nullptr;YouTubeAudioResources* preparedDecoder=nullptr;int readError=0;};
inline bool probeYouTubeAudio(const YouTubeSelection&,Log,uint64_t (*)(),bool,YouTubePcmCapture*);
struct YouTubeMotionSink {
    NativePresenter& presenter;Log log;uint64_t (*clockUs)();YouTubePictureObserver observer;
    bool steadyClock=false;uint64_t maxClockDrift=0;int64_t directEndUs=0;
    MediaPcm* audio=nullptr;bool shown=true,pending=false;int64_t pts=0,firstPts=-1,lastPts=-1;uint64_t origin=0,displayed=0,hiddenOutputs=0;
    PlaybackWait* waitControls=nullptr;
    static int pollWhileWaiting(void* context){
        auto& sink=*static_cast<YouTubeMotionSink*>(context);
        if(sink.audio->unhealthy())return -1;
#if defined(PSTUBE_NATIVE_BETA_UI) && !defined(PSTUBE_HTTP_HOST)
        sink.presenter.setHandlingFrameWait(true);
#endif
        int action=MediaControlPoll(MediaControlContext,*sink.audio,sink.log,sink.displayed);
#if defined(PSTUBE_NATIVE_BETA_UI) && !defined(PSTUBE_HTTP_HOST)
        sink.presenter.setHandlingFrameWait(false);
#endif
        return action;
    }
    YouTubeMotionSink(NativePresenter& p,Log l,uint64_t (*timer)()):presenter(p),log(l),clockUs(timer),observer{p,l}{}
    static bool consume(void* context,const SceVideodec2OutputInfo& out){auto& self=*static_cast<YouTubeMotionSink*>(context);if(!self.shown){++self.hiddenOutputs;return true;}
        if(!self.pending || self.pts<0 || (self.lastPts>=0 && self.pts<=self.lastPts)){self.log("youtube_motion_pts_error=1");return false;}
        bool first=self.firstPts<0;if(first){self.firstPts=self.pts;self.origin=self.clockUs();self.log("youtube_playback_anchor source_pts_us=%lld clock_us=%llu",(long long)self.firstPts,(unsigned long long)self.origin);}
        uint64_t timestamp=static_cast<uint64_t>(self.pts-self.firstPts),target=self.origin+timestamp;
        if(self.audio){
            if(!self.steadyClock || first){if(!self.audio->videoTarget(timestamp,target,directAudioTail(self.pts,self.directEndUs),self.waitControls))return false;if(first && self.steadyClock)self.origin=target;}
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
inline bool probeMovingYouTubeVideo(DecoderApi& api,NativePresenter& presenter,const YouTubeSelection& source,Log log,uint64_t (*clockUs)(),int64_t minimumPts=10000000,bool synchronizedAudio=false,unsigned clipSeconds=5,bool streamVideo=false,bool streamAudio=false,unsigned pauseAfterPictures=0,bool decodeAhead=false,bool steadyClock=false,bool captureAudit=false,unsigned outputWaitUs=0,bool cacheTransfers=false,bool guardedOutput=false,unsigned cancelAfterPictures=0,bool* intentionallyStopped=nullptr,bool stopWhilePaused=false,bool interactive=false,int64_t* restartPts=nullptr,int* completedAction=nullptr,int64_t* lastPresented=nullptr,bool* retryLowerResolution=nullptr,const char* diagnosticTag=nullptr,bool* reachedMediaEnd=nullptr,int* audioReadError=nullptr,VideoDenial* videoDenial=nullptr,VodAdaptation* adaptation=nullptr,
        DirectRefresh* background=nullptr,unsigned refreshCeiling=0,const std::string& refreshPlaylist={},NextVideoPreparation* preparation=nullptr,OpeningSponsor* opening=nullptr,
        VodRefusal* refusedTracks=nullptr){
    if(refusedTracks)*refusedTracks={};
    if(videoDenial)*videoDenial=VideoDenial::None;
    if(audioReadError)*audioReadError=0;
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
    const bool segmented=source.vodSegments.sabr.itag!=0;
    VodSabrInput segmentInput;
    DirectVideoRangeCache rangeCache(api,log);
    const size_t rangeSize=segmented?VodSabrInput::VideoLimit:playbackNetwork::window(source.height,playbackNetwork::active.load());
    HttpRangeReader reader(log,source.videoBytes);
    const char* stage="video_open";
    bool ok=source.fps>0 && source.fps<=60 && rangeCache.open(rangeSize);
    if(ok && segmented){
        minimumPts=boundedSeek(minimumPts,source.durationUs);
        ok=segmentInput.open(source.vodSegments,false,uint64_t(minimumPts/1000),rangeCache.memory.address,rangeSize,log);
        reader.attachSegmentReader(&segmentInput,VodSabrInput::read);
    }else if(ok){
        ok=reader.useExternalCache(static_cast<uint8_t*>(rangeCache.memory.address),rangeSize);
        reader.setClock(clockUs);reader.setRecoveryRetries(2);
        reader.setByteBudget((source.height>1440?(clipSeconds>300?4096ull:clipSeconds>120?2048ull:clipSeconds>60?640ull:320ull):(clipSeconds>300?1024ull:clipSeconds>120?512ull:96ull))*1024*1024);
        ok=ok && reader.openHttps(source.videoUrl.c_str(),"/app0/fixtures/pstube-ca.pem",source.agent.c_str());
    }
    auto* bytes=ok?static_cast<uint8_t*>(av_malloc(65536)):nullptr;
    auto* io=bytes?avio_alloc_context(bytes,65536,0,&reader,HttpRangeReader::avRead,nullptr,segmented?nullptr:HttpRangeReader::avSeek):nullptr;
    AVFormatContext* format=io?avformat_alloc_context():nullptr;AVPacket* packet=av_packet_alloc();int track=-1;ok=ok && format && packet;
    if(ok){io->seekable=segmented?0:AVIO_SEEKABLE_NORMAL;format->pb=io;format->flags|=AVFMT_FLAG_CUSTOM_IO;int rc=avformat_open_input(&format,nullptr,nullptr,nullptr);log("youtube_motion_open rc=%d segmented=%d",rc,segmented);ok=rc>=0;}
    if(ok){track=av_find_best_stream(format,AVMEDIA_TYPE_VIDEO,-1,-1,nullptr,0);ok=track>=0 && format->streams[track]->codecpar->codec_id==AV_CODEC_ID_VP9 && format->streams[track]->codecpar->width==source.width && format->streams[track]->codecpar->height==source.height;}
    int64_t mediaDuration=ok && format->duration!=AV_NOPTS_VALUE?format->duration:0;
    if(ok && mediaDuration<=0 && format->streams[track]->duration!=AV_NOPTS_VALUE)mediaDuration=av_rescale_q(format->streams[track]->duration,format->streams[track]->time_base,AVRational{1,1000000});
    if(segmented && source.durationUs>0)mediaDuration=source.durationUs;
    if(ok && interactive){int64_t requested=minimumPts;minimumPts=boundedSeek(requested,mediaDuration);log("youtube_seek_bounds requested_us=%lld bounded_us=%lld duration_us=%lld",(long long)requested,(long long)minimumPts,(long long)mediaDuration);}
    if(ok && !segmented && (interactive?minimumPts>0:minimumPts>30000000)){int64_t seekPts=av_rescale_q(minimumPts,AVRational{1,1000000},format->streams[track]->time_base);uint64_t begin=clockUs();int rc=av_seek_frame(format,track,seekPts,AVSEEK_FLAG_BACKWARD);log("youtube_start_seek rc=%d requested_us=%lld elapsed_us=%llu",rc,(long long)minimumPts,(unsigned long long)(clockUs()-begin));ok=rc>=0;}
#ifdef PSTUBE_NATIVE_BETA_UI
    if(ok){presenter.setBetaDuration(mediaDuration);presenter.updateBetaVideo(source.metadata);}
#endif
    if(ok)stage="keyframe";
    bool ready=false;unsigned scanned=0;int searchRc=0;int64_t lastSearchPts=-1;
    for(;ok && scanned<1800;++scanned){searchRc=av_read_frame(format,packet);if(searchRc<0){ok=false;break;}if(packet->stream_index==track && packet->pts!=AV_NOPTS_VALUE){lastSearchPts=av_rescale_q(packet->pts,format->streams[track]->time_base,AVRational{1,1000000});if((packet->flags&AV_PKT_FLAG_KEY) && (interactive || lastSearchPts>=minimumPts)){ready=true;break;}}av_packet_unref(packet);}ok=ok && ready;
    log("youtube_keyframe_search ok=%d packets=%u limit=1800 requested_us=%lld last_pts_us=%lld read_rc=%d",ok,scanned,(long long)minimumPts,(long long)lastSearchPts,searchRc);
    unsigned playbackFrames=static_cast<unsigned>(source.fps)*clipSeconds;if(ok && interactive){playbackFrames=boundedPlaybackFrames(clipSeconds,std::max(lastSearchPts,minimumPts),mediaDuration,static_cast<unsigned>(source.fps));ok=playbackFrames>=6;log("youtube_tail_window frames=%u fps=%d first_pts_us=%lld duration_us=%lld ok=%d",playbackFrames,source.fps,(long long)lastSearchPts,(long long)mediaDuration,ok);}
    if(ok)stage="video_prebuffer";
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
    const bool timedWindow=interactive && decodeAhead && streamVideo && streamAudio &&
        !segmented && guardedOutput && clipSeconds==600 && target==clipSeconds*unsigned(source.fps);
    // Keep audio bounded by the existing allocation. Let the decoder observe
    // the first packet of the next window even for 60 fps sources.
    const unsigned pictureLimit=timedWindow?clipSeconds*60u+1:target;
    int64_t nextWindow=-1;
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
        DecoderApi& api;Log log;MediaPcm pcm;DirectBlock memory;pthread_t writer{};bool running=false,writerOk=false,streaming=false,outputClosed=false;uint64_t startupWire=0;const YouTubeSelection* source=nullptr;uint64_t (*timer)();YouTubePcmCapture capture;std::unique_ptr<HttpRangeReader> prepared;std::unique_ptr<YouTubeAudioResources> preparedDecoder;DirectVideoRangeCache audioRange;VodSabrInput segmentInput;
        AudioClip(DecoderApi& a,Log l,uint64_t (*clock)()):api(a),log(l),pcm(l,clock),timer(clock),audioRange(a,l){}
        bool allocate(){memory.size=3*1024*1024;int rc=api.allocateDirect(0,api.directLimit(),memory.size,0x4000,12,&memory.offset);log("youtube_pcm_allocate rc=0x%08x",static_cast<unsigned>(rc));if(rc){memory.offset=-1;return false;}
            rc=api.mapDirect(&memory.address,memory.size,0x33,0,memory.offset,0x4000);log("youtube_pcm_map rc=0x%08x",static_cast<unsigned>(rc));capture.samples=static_cast<int16_t*>(memory.address);return !rc && memory.address;}
        static void* feed(void* context){auto& self=*static_cast<AudioClip*>(context);self.writerOk=(self.streaming?probeYouTubeAudio(*self.source,self.log,self.timer,false,&self.capture):self.pcm.write(self.capture.samples+8192*2,static_cast<unsigned>(self.capture.frames-8192))) && self.pcm.endInput();if(!self.writerOk)self.pcm.cancel();return nullptr;}
        bool primeStream(const YouTubeSelection& selection,int64_t startUs=0){streaming=true;source=&selection;capture.sink=&pcm;
            const bool segmented=selection.vodSegments.sabr.itag!=0;
            size_t capacity=segmented?VodSabrInput::AudioLimit:524288;
            if(!audioRange.open(capacity))return false;
            prepared.reset(new HttpRangeReader(log,selection.audioBytes));
            prepared->setCancellationFlag(&capture.cancel);
            bool primed=false;
            if(segmented){
                primed=segmentInput.open(selection.vodSegments,true,uint64_t(std::max<int64_t>(0,startUs)/1000),
                                         audioRange.memory.address,capacity,log);
                prepared->attachSegmentReader(&segmentInput,VodSabrInput::read);
            }else{
                if(!prepared->useExternalCache(static_cast<uint8_t*>(audioRange.memory.address),capacity))return false;
                prepared->setClock(timer);prepared->setRecoveryRetries(2);
                primed=prepared->openHttps(selection.audioUrl.c_str(),"/app0/fixtures/pstube-ca.pem",selection.agent.c_str());
                uint8_t first=0;primed=primed && prepared->read(&first,1)==1 && prepared->seek(0,SEEK_SET)==0;
            }
            log("youtube_audio_transport_prime ok=%d wire_bytes=%llu owner=ui",primed,(unsigned long long)prepared->transferredBytes());if(!primed){NativePlaybackError="Audio connection could not start. Please retry the video.";reportAllocationAudit(log,"audio_prime_failed");return false;}capture.preparedReader=prepared.get();pcm.configureSampleClock(true);if(!pcm.configureCapacity(MediaPcm::StreamingReserveBlocks) || !pcm.open())return false;
            if(!prepareAudioDecoder(preparedDecoder,*prepared,log) ||
               !resumeLongAudio(preparedDecoder,*prepared,startUs,log)){NativePlaybackError="Audio preparation failed";reportAllocationAudit(log,"audio_demux_prepare_failed");return false;}capture.preparedDecoder=preparedDecoder.get();return true;}
        bool prepareStream(const YouTubeSelection& selection){if(!preparedDecoder && !primeStream(selection))return false;
            pthread_attr_t attr;int rc=pthread_attr_init(&attr);if(rc)return false;rc=pthread_attr_setstacksize(&attr,2*1024*1024);if(!rc)rc=pthread_create(&writer,&attr,feed,this);pthread_attr_destroy(&attr);running=!rc;log("youtube_audio_producer_start rc=%d bounded_pcm_blocks=%u startup_blocks=%u",rc,MediaPcm::StreamingReserveBlocks,MediaPcm::StartupReserveBlocks);bool ready=running && pcm.prebuffer(MediaPcm::StartupReserveBlocks,30000000);if(!ready){NativePlaybackError="Audio initialization failed. Please retry the video.";reportAllocationAudit(log,"audio_prepare_failed");}startupWire=capture.wireBytes.load();return ready;}
        bool start(){if(streaming)return running && pcm.start();pcm.configureSampleClock(true);if(!pcm.configureCapacity(8) || !pcm.open() || !pcm.write(capture.samples,8192) || !pcm.start())return false;
            pthread_attr_t attr;int rc=pthread_attr_init(&attr);if(rc)return false;rc=pthread_attr_setstacksize(&attr,256*1024);if(!rc)rc=pthread_create(&writer,&attr,feed,this);pthread_attr_destroy(&attr);running=!rc;log("youtube_pcm_feeder_start rc=%d",rc);return running;}
        bool finish(bool drain){bool hadWriter=running;if(!drain){capture.cancel=true;pcm.cancel();}if(running){pthread_join(writer,nullptr);running=false;}outputClosed=pcm.finish(drain && writerOk);bool ok=outputClosed && (!drain || writerOk);if(streaming && hadWriter)log("youtube_audio_stream_result ok=%d wire_bytes=%llu startup_wire_bytes=%llu wire_during_playback=%llu",ok,(unsigned long long)capture.wireBytes.load(),(unsigned long long)startupWire,(unsigned long long)(capture.wireBytes.load()-startupWire));return ok;}
        bool close(){bool ok=true;if(memory.address){int rc=api.unmap(memory.address,memory.size);log("youtube_pcm_unmap rc=0x%08x",static_cast<unsigned>(rc));ok=!rc;memory.address=nullptr;}if(memory.offset>=0){int rc=api.releaseDirect(memory.offset,memory.size);log("youtube_pcm_release rc=0x%08x",static_cast<unsigned>(rc));ok=ok && !rc;memory.offset=-1;}return ok;}
        ~AudioClip(){finish(false);preparedDecoder.reset();prepared.reset();close();}
    } audioClip(api,log,clockUs);
    auto prepareAudio=[&](int64_t startPts){if(!synchronizedAudio)return true;if(!streamAudio && !audioClip.allocate())return false;audioClip.capture.frames=uint64_t(target)*48000/source.fps;audioClip.capture.startFrame=static_cast<uint64_t>(startPts)*48000/1000000;
        bool ready=streamAudio?audioClip.prepareStream(source):probeYouTubeAudio(source,log,clockUs,false,&audioClip.capture);log("youtube_av_audio_prepared ok=%d start_frame=%llu frames=%llu",ready,(unsigned long long)audioClip.capture.startFrame,(unsigned long long)audioClip.capture.frames);return ready;};
    if(ok && synchronizedAudio && !interactive)ok=prepareAudio(clip.entries[0].pts);
    // A direct range may be refused during open/keyframe search, before any
    // decoder or audio worker has started. Keep this separate from failures
    // inside the running pipeline, which require the existing teardown gates.
    auto readRefusals=[&](){
        if(segmented){
            if(segmentInput.protectionStatus || audioClip.segmentInput.protectionStatus)return VodRefusal{};
            return VodRefusal{segmentInput.denied,audioClip.segmentInput.denied};
        }
        return VodRefusal{reader.videoRangeDenied(),audioClip.prepared && audioClip.prepared->videoRangeDenied()};
    };
    if(ok)stage="audio_prime";
    if(ok && streamAudio && synchronizedAudio)ok=audioClip.primeStream(source,minimumPts);
    const bool deniedAtOpen=interactive && !ok && readRefusals().any();
    if(ok && opening)opening->publish(source.durationUs,clockUs);
    if(ok)stage="packet_queue";
    VideoPacketStream stream(api,log,reader,format,packet,track,clockUs);bool oldSerialize=MediaSerializeAudioParser,oldFair=MediaFairAudioParser,oldVideoGate=MediaSerializeVideoAudio;
    if(streamVideo){MediaSerializeVideoAudio=false;MediaSerializeAudioParser=false;MediaFairAudioParser=false;log("video_stream_native_gate enabled=0 parser_audio_gate=0 packet_integrity_and_handoff_fix=1");if(ok && interactive){
        const auto& policy=nativeBufferProfile(NativeBufferLevel);
        NativeBufferedVideoUs.store(-1,std::memory_order_relaxed);
        if(background && !segmented)stream.allowDeniedTail();
        ok=stream.configurePlayback(policy,source.fps);
        log("video_buffer_profile level=%s target_seconds=%u limit_mib=%u fps=%d",policy.name,policy.seconds,policy.videoMiB,source.fps);
    }else if(ok && source.height>1440)ok=stream.configureBuffer(96,2u*1024*1024,8u*1024*1024);if(ok)ok=stream.open();for(unsigned i=0;ok && i<clip.count;++i)ok=stream.push(static_cast<const uint8_t*>(clip.memory.address)+clip.entries[i].offset,clip.entries[i].size,clip.entries[i].pts);if(interactive && ok)ok=clip.close();}
    YouTubeMotionSink sink(presenter,log,clockUs);sink.steadyClock=steadyClock;if(interactive && !segmented)sink.directEndUs=mediaDuration;log("youtube_clock_mode steady=%d",steadyClock);unsigned coded=0,hidden=0,compound=0,packets=0;bool pauseDone=false;VideoRebufferStats rebufferStats;
    presenter.resetMetrics();
    bool audioRestartSafe=false,videoRefreshSafe=deniedAtOpen && audioClip.finish(false);
    if(ok)stage="decoder_start";
    if(ok && decodeAhead){PictureAudit audit(api,log);static unsigned diagnosticCount=0;unsigned diagnosticIndex=0;bool diagnosticReady=false;
        if(diagnosticTag && diagnosticCount<4){diagnosticIndex=++diagnosticCount;audit.setBestEffort();diagnosticReady=audit.open(source.width,source.height,std::min(target,static_cast<unsigned>(source.fps)*20),128);log("youtube_diagnostic_capture index=%u tag=%s opened=%d requested_us=%lld frames_cap=%u encoded_cap_mib=128",diagnosticIndex,diagnosticTag,diagnosticReady,(long long)minimumPts,std::min(target,static_cast<unsigned>(source.fps)*20));}
        if(captureAudit)ok=audit.open(source.width,source.height,target,source.height>1440?256:64);
        DecodeAhead decoded(api,stream,log,clockUs,source.width,source.height,target);decoded.allowQueueRebuild=interactive && !segmented && minimumPts==0;decoded.hdr10=source.hdr10;if(!source.hdr10 && (captureAudit || diagnosticReady))decoded.setAudit(&audit);ok=ok && decoded.setNativePipeline(nativePipelineForPlayback(source.height,interactive && minimumPts>0)) && decoded.setGuardedOutput(guardedOutput) && decoded.setCompletionWait(outputWaitUs) && decoded.setCacheTransfers(cacheTransfers);
        if(timedWindow)decoded.limitByTime(clipSeconds);
        ok=ok && decoded.setProgressiveOptimization(!(interactive && minimumPts>0)) && (!interactive || decoded.setDiscardBefore(minimumPts));
        log("youtube_seek_decoder_mode progressive_optimization=%d requested_us=%lld native_pipeline=%u",!(interactive && minimumPts>0),(long long)minimumPts,nativePipelineForPlayback(source.height,interactive && minimumPts>0));
        ok=ok && (source.height<=1440 || decoded.configureBuffer(4,3,interactive && guardedOutput && source.fps>=50 && source.width==3840 && source.height==2160)) && decoded.open() && decoded.start() && decoded.waitInitialized() && stream.start() && (interactive ? stream.prebuffer(std::min({target,48u,static_cast<unsigned>(source.fps)})) : (source.height<=1440 || stream.prebuffer(std::min(48u,target)))) && decoded.prebuffer();if(ok && interactive){stage="audio_prepare";SceVideodec2OutputInfo first{};int64_t firstPts=-1;ok=decoded.front(first,firstPts) && prepareAudio(firstPts);log("youtube_seek_landing requested_us=%lld displayed_us=%lld preroll_keyframe_us=%lld ok=%d",(long long)minimumPts,(long long)firstPts,(long long)lastSearchPts,ok);}
#ifdef PSTUBE_NATIVE_BETA_UI
        if(ok && interactive)ok=presenter.endLoading();
#endif
        if(ok){stage="audio_start";sink.audio=&audioClip.pcm;ok=audioClip.start();}
        struct DeliveryReserve{
            VideoPacketStream& stream;
            VideoRebufferStats& stats;
            unsigned fps;
            static int ready(void* context){
                auto& reserve=*static_cast<DeliveryReserve*>(context);
                return reserve.stream.refillReadiness(std::max(32u,reserve.stats.deliverySeconds*reserve.fps));
            }
        };
        DeliveryTrend trend;
        const auto demand=averageVideoRate(source.videoBytes,mediaDuration);
        DeliveryReserve reserve{stream,rebufferStats,static_cast<unsigned>(source.fps)};
        VideoCatchUp catchUp;
        bool naturalTail=false;
        PlaybackWait controls{YouTubeMotionSink::pollWhileWaiting,&sink};
        MediaPcm::BufferHold refillHold{audioClip.pcm};
        auto handleAction=[&](int action){
            if(!action)return false;
            controlAction=action;
            if(action<0 || action>6 || action==5){stage="controller";ok=false;return true;}
            requestedStop=true;
            stopAt=static_cast<unsigned>(sink.displayed);
            log("youtube_controller_stop pictures=%u intentional=1",stopAt);
            return true;
        };
        if(ok)stage="playback";
        while(ok && sink.displayed+catchUp.skipped<pictureLimit){
            if(decoded.atEnd()){naturalTail=true;break;}
            if(interactive && handleAction(MediaControlPoll(MediaControlContext,audioClip.pcm,log,sink.displayed)))break;
            // The first poll initializes the controls. Subsequent waits can
            // redraw the transport over the last successfully displayed frame.
            if(interactive && sink.displayed)sink.waitControls=&controls;
            if(cancelAfterPictures && sink.displayed>=cancelAfterPictures){if(stopWhilePaused && !audioClip.pcm.holdPausedForStop(1000000)){ok=false;break;}requestedStop=true;log("youtube_requested_stop pictures=%llu pts_us=%lld intentional=1",(unsigned long long)sink.displayed,(long long)sink.lastPts);break;}
            if(pauseAfterPictures && !pauseDone && sink.displayed>=pauseAfterPictures){
                log("youtube_av_pause_begin pictures=%llu pts_us=%lld decode_ahead=1",(unsigned long long)sink.displayed,(long long)sink.lastPts);
                uint64_t pauseBegin=clockUs();ok=audioClip.pcm.pauseFor(2000000);pauseDone=true;log("youtube_av_pause_result ok=%d pictures=%llu decode_ahead=1 intentional=1 elapsed_us=%llu pts_us=%lld",ok,(unsigned long long)sink.displayed,(unsigned long long)(clockUs()-pauseBegin),(long long)sink.lastPts);if(!ok)break;
            }
            if(preparation && interactive && !segmented && NativeEndMode==0 && !reader.videoRangeDenied())
                preparation->poll(sink.lastPts,mediaDuration,NativeBufferedVideoUs.load(std::memory_order_relaxed),NativeAccessToken);
            if(background && sink.lastPts>=0 && reader.videoRangeDenied())
                background->start(source,refreshCeiling,refreshPlaylist,log);
            if(adaptation && !segmented && !reader.videoRangeDenied() && !source.hdr10 && sink.lastPts>=0 &&
               NativeFormats.choice.automatic() && adaptation->ready(clockUs())){
                const int64_t ahead=NativeBufferedVideoUs.load(std::memory_order_relaxed)-sink.lastPts;
                auto rate=trend.observe(reader.lastDelivery(),demand,ahead,sink.lastPts-sink.firstPts,
                    mediaDuration-sink.lastPts,rebufferStats.deliverySeconds>0);
                if(rate && adaptation->propose(source,rate,mediaDuration,
                    [](const std::string& url){return mediaExpired(url,time(nullptr));})){
                    log("vod_auto_reduce current=%d next=%u rate_bps=%llu demand_bps=%llu reserve_us=%lld",
                        source.videoItag,adaptation->pending,(unsigned long long)rate,
                        (unsigned long long)demand,(long long)ahead);
                    controlAction=4;requestedStop=true;stopAt=static_cast<unsigned>(sink.displayed);
                    break;
                }
            }
            if(interactive && !waitForVideoBuffer(decoded,refillHold,log,clockUs,decoded.refillTarget(),
                rebufferStats,source.height>1440?DeliveryReserve::ready:nullptr,&reserve,3000,sink.waitControls)){
                if(handleAction(controls.action))break;
                stage="buffer_wait";naturalTail=decoded.atEnd();ok=naturalTail;break;
            }
            SceVideodec2OutputInfo picture{};int64_t timestamp=-1;if(!decoded.front(picture,timestamp)){stage="decoded_frame";naturalTail=decoded.atEnd();ok=naturalTail;break;}
            if(interactive && sink.firstPts>=0 && sink.displayed+catchUp.skipped+1<pictureLimit){
                uint64_t audioUs=0;
                bool healthy=audioClip.pcm.clockSnapshot(audioUs);
                if(catchUp.late(healthy,audioUs,sink.firstPts,sink.lastPts,timestamp) &&
                   catchUp.discard(sink.firstPts,timestamp,decoded.nextTimestamp(),audioUs)){
                    decoded.pop();
                    continue;
                }
            }
            sink.shown=true;sink.pending=true;sink.pts=timestamp;
            bool presented=YouTubeMotionSink::consume(&sink,picture);
            decoded.pop();
            if(!presented){
                if(handleAction(controls.action))break;
                ok=false;stage="presentation";break;
            }
        }
        log("native_wait_controls polls=%u longest_us=%llu action=%d",controls.polls,
            (unsigned long long)controls.longestUs,controls.action);
        uint64_t finishBegin=clockUs();
        bool audioOk=requestedStop?audioClip.finish(false):true;
        bool decodeOk=requestedStop?decoded.finishCancelled():decoded.finish(ok);
        bool streamOk=stream.finish();
        if(!requestedStop)audioOk=audioClip.finish(ok && decodeOk && streamOk);
        if(timedWindow && ok && naturalTail && !requestedStop && decodeOk && streamOk &&
           audioOk && !audioClip.capture.readError && reader.healthy() && !reader.videoRangeDenied() &&
           sink.firstPts>=0 && sink.lastPts>=sink.firstPts && decoded.nextWindowPts()>sink.lastPts &&
           decoded.nextWindowPts()-sink.firstPts>=int64_t(clipSeconds)*1000000 &&
           sink.displayed+catchUp.skipped==decoded.queued){
            nextWindow=decoded.nextWindowPts();
            log("youtube_window_boundary first_us=%lld last_us=%lld next_us=%lld presented=%llu",
                (long long)sink.firstPts,(long long)sink.lastPts,(long long)nextWindow,
                (unsigned long long)sink.displayed);
        }
        const bool blackOutro=ok && interactive && guardedOutput && !segmented && !requestedStop &&
            !sink.observer.nonblack && decodeOk && streamOk && audioOk && reader.healthy() &&
            !reader.videoRangeDenied() && !audioClip.capture.readError &&
            completedBlackOutro(minimumPts,sink.firstPts,sink.lastPts,mediaDuration,sink.displayed,
                                target,stream.reachedCleanEof());
        if(blackOutro)log("native_black_outro accepted=1 frames=%u clean_eof=1",target);
        const bool completedFrames=requestedStop?sink.displayed==stopAt:
            nextWindow>=0 || (!timedWindow && sink.displayed+catchUp.skipped==target) ||
            (naturalTail && mediaDuration>0 && sink.lastPts>=0 && mediaDuration-sink.lastPts<=250000);
        ok=ok && decodeOk && streamOk && audioOk && completedFrames &&
           (sink.observer.nonblack || requestedStop || blackOutro);
        if(requestedStop)log("youtube_cancel_cleanup ok=%d elapsed_us=%llu",ok,(unsigned long long)(clockUs()-finishBegin));
        if(!ok && interactive){
            log("native_pipeline_failure stage=%s decode_ok=%d video_ok=%d audio_ok=%d tail=%d stopped=%d nonblack=%d",
                stage,decodeOk,streamOk,audioOk,naturalTail,requestedStop,sink.observer.nonblack);
        }
        if(ok)stage="cleanup";
        coded=decoded.coded;packets=decoded.packets;compound=decoded.superframes;hidden=decoded.hiddenInputs;sink.hiddenOutputs=decoded.hiddenOutputs;presenter.report(source.width,source.height);
        log("youtube_sync max_lag_us=%llu skipped=%llu",(unsigned long long)catchUp.maxLagUs,(unsigned long long)catchUp.skipped);
        log("youtube_rebuffer_summary events=%u wait_us=%llu max_wait_us=%llu brief_waits_without_pause=%u",rebufferStats.events,(unsigned long long)rebufferStats.waitUs,(unsigned long long)rebufferStats.maxWaitUs,rebufferStats.briefWaits);
        log("youtube_decode_budget over_16ms=%llu over_33ms=%llu flush_calls=%llu",
            (unsigned long long)decoded.metrics.over60,(unsigned long long)decoded.metrics.over30,
            (unsigned long long)decoded.metrics.flushCalls);
        log("youtube_decode_ahead_metrics calls=%llu total_us=%llu max_us=%llu gate_wait_us=%llu network_bytes_during_playback=%llu",(unsigned long long)decoded.metrics.calls,(unsigned long long)decoded.metrics.totalUs,(unsigned long long)decoded.metrics.maxUs,(unsigned long long)decoded.gateWait,(unsigned long long)(reader.transferredBytes()-bufferedWire));
        log("youtube_steady_clock_metrics enabled=%d max_drift_us=%llu",steadyClock,(unsigned long long)sink.maxClockDrift);
        if(captureAudit && ok){
            ok=audit.save(PSTUBE_LOGS "/pstube-react-native-v200-source.ivf",PSTUBE_LOGS "/pstube-react-native-v200-pictures.bin");
        }
        if(diagnosticReady){
            const char* captureRoot=PSTUBE_LOGS "/";
            char encodedPath[160],samplePath[160];snprintf(encodedPath,sizeof(encodedPath),"%spstube-react-native-v200-audit-%03u-%s-source.ivf",captureRoot,diagnosticIndex,diagnosticTag);snprintf(samplePath,sizeof(samplePath),"%spstube-react-native-v200-audit-%03u-%s-pictures.bin",captureRoot,diagnosticIndex,diagnosticTag);
            bool saved=audit.save(encodedPath,samplePath,true);log("youtube_diagnostic_saved index=%u ok=%d playback_ok=%d requested_us=%lld",diagnosticIndex,saved,ok,(long long)minimumPts);
        }
        bool auditClosed=audit.close();bool released=decoded.close();
        // The audio worker is joined at this point. Never retry user stops,
        // stream errors, decoder failures or partial cleanup.
        audioRestartSafe=interactive && !requestedStop && !controlAction && !segmented &&
            decoded.closedForAudioRestart() && audioOk && streamOk && released && auditClosed;
        // Video can still have queued packets when the audio reader is refused.
        // The decoder and PCM port must have closed cleanly in either case.
        videoRefreshSafe=interactive && !requestedStop && !controlAction &&
            readRefusals().safeAfterWorkers(streamOk,ok,decoded.closedForVideoRefresh(),
                audioClip.outputClosed,audioClip.capture.readError,released && auditClosed);
        if(retryLowerResolution)*retryLowerResolution=released && auditClosed && audioOk && streamOk && decoded.canRetryLowerResolution();ok=ok && released && auditClosed;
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
    if(streamVideo){bool stopped=stream.finish();bool released=stream.close();audioRestartSafe=audioRestartSafe && stopped && released;videoRefreshSafe=videoRefreshSafe && released;if(retryLowerResolution)*retryLowerResolution=*retryLowerResolution && stopped && released;ok=ok && stopped && released;}MediaSerializeAudioParser=oldSerialize;MediaFairAudioParser=oldFair;MediaSerializeVideoAudio=oldVideoGate;
    bool audioClosed=audioClip.close();bool clipClosed=clip.close();if(retryLowerResolution)*retryLowerResolution=*retryLowerResolution && audioClosed && clipClosed;ok=ok && audioClosed && clipClosed && (streamVideo || reader.transferredBytes()==bufferedWire);
    av_packet_free(&packet);avformat_close_input(&format);if(io){av_freep(&io->buffer);avio_context_free(&io);}else av_free(bytes);reader.cancel();reader.report();reader.close();bool rangeClosed=rangeCache.close();ok=ok && rangeClosed;if(retryLowerResolution)*retryLowerResolution=*retryLowerResolution && rangeClosed;
    const VodRefusal refused=readRefusals();
    if(!refused.any() && !ok && audioReadError && audioRestartSafe && audioClosed && clipClosed && rangeClosed &&
       reader.healthy() && audioClip.capture.readError==AVERROR(ENOMEM)){
        audioClip.preparedDecoder.reset();
        audioClip.prepared.reset();
        if(audioClip.audioRange.close())*audioReadError=audioClip.capture.readError;
    }
    // A user command during the buffered tail wins over a speculative refresh.
    const bool cancelledTail=requestedStop && ok && refused.any();
    const bool rangeAccepted=cancelledTail || (reader.healthy() && !refused.any());
    if(videoDenial && interactive && !cancelledTail && refused.any()){
        if(refusedTracks)*refusedTracks=refused;
        audioClip.preparedDecoder.reset();
        audioClip.prepared.reset();
        const bool audioRangeClosed=audioClip.audioRange.close();
        const bool closed=videoRefreshSafe && audioClosed && clipClosed && rangeClosed && audioRangeClosed;
        *videoDenial=refused.classify(segmented,requestedStop || controlAction,closed,sink.displayed!=0,sink.lastPts);
        log("vod_refusal video=%d audio=%d segmented=%d closed=%d decision=%d",
            refused.video,refused.audio,segmented,closed,int(*videoDenial));
    }
    if(segmented && !ok){
        if(segmentInput.protectionStatus || audioClip.segmentInput.protectionStatus){
            if(videoDenial)*videoDenial=VideoDenial::Verification;
            NativePlaybackError="YouTube requires verification to deliver this video.";
        }
        else if(NativePlaybackError.empty())
            NativePlaybackError="The on-demand stream could not deliver playable segments.";
    }
    if(interactive && (!ok || !rangeAccepted)){
        const auto buffered=NativeBufferedVideoUs.load(std::memory_order_relaxed);
        log("native_playback_failure stage=%s height=%d fps=%d segmented=%d requested_us=%lld last_us=%lld frames=%llu target=%u video_buffer_end_us=%lld audio_read_rc=%d range_ok=%d denied=%d",
            stage,source.height,source.fps,segmented,(long long)minimumPts,(long long)sink.lastPts,
            (unsigned long long)sink.displayed,target,(long long)(sink.displayed?buffered:-1),
            audioClip.capture.readError,reader.healthy(),reader.videoRangeDenied());
#ifdef PSTUBE_NATIVE_BETA_UI
        if(sink.displayed)log("native_playback_audio buffered_ms=%u underruns=%llu",NativeAudioBufferedMs,(unsigned long long)NativeAudioUnderruns);
#endif
    }
    log("youtube_motion_result ok=%d displayed=%llu target=%u coded=%u packets=%u superframes=%u hidden_inputs=%u hidden_outputs=%llu first_pts_us=%lld last_pts_us=%lld pipeline=%u audio_output=%d",ok && rangeAccepted,(unsigned long long)sink.displayed,target,coded,packets,compound,hidden,(unsigned long long)sink.hiddenOutputs,(long long)sink.firstPts,(long long)sink.lastPts,guardedOutput?nativePipelineForPlayback(source.height,interactive && minimumPts>0):1u,synchronizedAudio);bool result=ok && rangeAccepted;if(reachedMediaEnd)*reachedMediaEnd=result && !requestedStop && mediaDuration>0 && sink.lastPts>=0 && mediaDuration-sink.lastPts<=250000;log("youtube_media_end reached=%d duration_us=%lld last_pts_us=%lld",reachedMediaEnd && *reachedMediaEnd,(long long)mediaDuration,(long long)sink.lastPts);if(lastPresented)*lastPresented=sink.lastPts;if(intentionallyStopped)*intentionallyStopped=result && requestedStop;
    if(result && !requestedStop && nextWindow>=0 && restartPts)*restartPts=nextWindow;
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
    if(prepared && prepared->firstSample){
        if(skipRemaining<prepared->firstSample)ok=false;
        else skipRemaining-=prepared->firstSample;
    }
    bool alignSegmentAudio=reader.isSegmented() && capture && capture->sink;
    const unsigned packetBudget=capture && capture->sink?static_cast<unsigned>(std::min<uint64_t>(1048576,4096+capture->startFrame/120+capture->frames/120)):4096;
    log("youtube_audio_packet_budget packets=%u start_frame=%llu target_frames=%llu",packetBudget,(unsigned long long)(capture?capture->startFrame:0),(unsigned long long)target);
    for(unsigned i=0;ok && i<packetBudget && samples<target;++i){if(capture && capture->cancel){ok=false;break;}
        if(outputAudio){++MediaParserWaiters;pthread_mutex_lock(&MediaAudioParserMutex);--MediaParserWaiters;}
        int readRc=prepared?prepared->readPacket():av_read_frame(format,packet);if(capture)capture->wireBytes=reader.transferredBytes();if(outputAudio)pthread_mutex_unlock(&MediaAudioParserMutex);
        // FFmpeg may return a partial packet after the underlying range failed.
        if(readRc>=0 && !reader.healthy()){
            av_packet_unref(packet);
            log("youtube_audio_failure stage=source denied=%d",reader.videoRangeDenied());
            ok=false;break;
        }
        if(readRc<0){
            if(capture && !capture->cancel && reader.healthy() && !reader.isSegmented())capture->readError=readRc;
            log("youtube_audio_failure stage=read rc=%d retained=%llu decoded=%llu",readRc,(unsigned long long)samples,(unsigned long long)decodedSamples);ok=false;break;}
        if(packet->stream_index==track){int sent=avcodec_send_packet(codec,packet);ok=sent>=0;if(!ok)log("youtube_audio_failure stage=send rc=%d",sent);
            while(ok && samples<target){int rc=avcodec_receive_frame(codec,frame);if(rc==AVERROR(EAGAIN)||rc==AVERROR_EOF)break;if(rc<0){log("youtube_audio_failure stage=receive rc=%d",rc);ok=false;break;}decodedSamples+=frame->nb_samples;
                if(alignSegmentAudio){
                    const auto pts=frame->best_effort_timestamp!=AV_NOPTS_VALUE?frame->best_effort_timestamp:frame->pts;
                    if(pts==AV_NOPTS_VALUE){ok=false;break;}
                    const int64_t first=av_rescale_q(pts,format->streams[track]->time_base,AVRational{1,48000});
                    skipRemaining=uint64_t(std::max<int64_t>(0,int64_t(capture->startFrame)-first));
                    alignSegmentAudio=false;
                }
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
    if(prepared && prepared->directMp4){
        const auto& stats=prepared->indexStats;
        log("youtube_audio_index pooled=%u missed=%u failures=%u largest_request=%zu",
            stats.pooled,stats.missed,stats.failures,stats.largest);
    }
    log("youtube_audio_decode streaming_sink=%d retained_frames=%llu",capture && capture->sink,(unsigned long long)samples);
    log("youtube_audio_probe ok=%d decoded_samples=%llu retained_samples=%llu audio_output=%d start_seconds=%u levels_measured=%d peak=%u nonzero_samples=%llu",ok && reader.healthy(),(unsigned long long)decodedSamples,(unsigned long long)samples,outputAudio,outputAudio?10:0,measureLevels,peak,(unsigned long long)nonzero);return ok && reader.healthy();
}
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
    bool selected=smarttube::selectLiveHls(body,request.url,livePlaylistLimit(source.height),60,best,error,&diagnostic,"original",true);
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
    for(auto profile:{smarttube::Ios,smarttube::WebSafari}){
        if(!NativeAccessToken.empty() || source.height<=1080 || liveHasTargetRoute(best,source.directLive,unsigned(source.height)))break;
        auto request=smarttube::videoInfoRequest(source.metadata.id,profile,source.liveInventoryRequest.visitorData,{{},0,newPlaybackNonce(),NativeLiveScreen});
        PlayerResponseStream parser;std::shared_ptr<CURL> playerConnection(curl_easy_init(),curl_easy_cleanup);
        log("native_live_manifest_compare profile=%u playlist_edge=%u direct_edge=%u advertised_edge=%u",profile,best,source.directLive.quality(),source.adaptiveLive.quality());
        if(!fetchPlayerInventory(request,parser,log,4,playerConnection.get()) || !parser.finish())continue;
        auto info=smarttube::playerInfo(parser.root);
        for(const auto& offer:parser.highOffers)log("native_live_high_offer profile=%u %s",profile,offer.c_str());
        if(info.videoId==source.metadata.id){
            retainLiveDash(source,info,request);
            considerLiveRoutes(source.adaptiveLive,source.directLive,info,request,source.height,&source.intermediateLive,&source.liveTracks);
        }
        log("native_live_offer profile=%u status=%.32s streams=%zu live=%d offered_edge=%d adaptive_edge=%u manifest=%d",profile,info.status.c_str(),info.streams.size(),info.live,parser.offeredVideoEdge,source.adaptiveLive.quality(),!info.hls.empty());
        if(info.videoId!=source.metadata.id || !info.live || info.status!="OK" || info.hls.empty() || info.hls==source.liveUrl)continue;
        auto candidate=source;candidate.liveUrl=info.hls;candidate.agent=request.userAgent;
        candidate.liveInventoryRequest=request;
        candidate.liveInventoryConnection=std::move(playerConnection);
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
        bool parsed=fetched && manifest.select(document,offer.first,offer.second,source.height,source.directLive,&source.intermediateLive,&source.liveTracks);
        log("native_live_dash fetched=%d parsed=%d bytes=%zu direct_edge=%u",fetched,parsed,document.size(),source.directLive.quality());
    }
    if(source.directLive.quality() && source.directLive.quality()>=source.adaptiveLive.quality())source.adaptiveLive=source.directLive;
    log("native_live_dash_offers count=%zu selected_template=%d",source.liveDash.size(),!source.adaptiveLive.dashMedia.empty());
    source.livePlaylistEdge=best;
    log("native_live_quality ceiling=%d playlist_edge=%u adaptive_edge=%u direct_edge=%u",source.height,best,source.adaptiveLive.quality(),source.directLive.quality());
    return changed;
}
inline LiveTrackInventory reloadLiveTracks(const smarttube::Request& request,const std::string& id,unsigned ceiling,
                                          Log log,std::atomic<bool>& cancelled,CURL* playerConnection){
    LiveTrackInventory inventory;
    smarttube::PlayerInfo info;
    int listed=0;
    {
        PlayerResponseStream parser;
        if(!fetchPlayerInventory(request,parser,log,4,playerConnection,&cancelled,&inventory.transientFailure) ||
           cancelled.load() || !parser.finish())return inventory;
        listed=parser.offeredVideoEdge;
        info=smarttube::playerInfo(parser.root);
    }
    inventory.matchedLive=refreshDirectLiveVideo(info,id,request.userAgent,ceiling,inventory.track,
        [&](const std::string& url,std::string& document){
            smarttube::Request manifest;manifest.httpGet=true;manifest.url=url;manifest.userAgent=request.userAgent;
            return !cancelled.load() && ytFetch(manifest,document,log,&cancelled,LiveDashManifest::Limit,nullptr,nullptr,4);
        });
    if(inventory.matchedLive && safeDashUrl(info.hls) && info.hls.find(char(0))==std::string::npos)inventory.playlistUrl=std::move(info.hls);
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
inline bool probeRealYouTube(DecoderApi& api,NativePresenter& presenter,Log log,uint64_t (*clockUs)(),bool baseline=true,unsigned startHeight=2160,int64_t startPosition=130000000,int64_t* resumePosition=nullptr,const char* selectedVideoId=nullptr,bool knownLive=false,const std::string& playlistId={},NextVideoPreparation* preparation=nullptr){
    NativeFormats={};NativeFormats.ceiling=startHeight;
    NativeRequestedVideoLive=knownLive;
    NativeBroadcast=smarttube::BroadcastState::Unknown;NativeHdrChanged=false;NativeHdrFailedForVideo=false;NativePlaybackCompleted=false;NativeHistoryPlaybackUrl.clear();NativeHistoryWatchUrl.clear();NativeHistoryPositionUs=0;NativeHistoryPlayedUs=0;char videoId[12];if(selectedVideoId){if(!validTestVideoId(selectedVideoId))return false;memcpy(videoId,selectedVideoId,12);}else if(!loadTestVideoId(videoId,log))return false;
    presenter.setParallelPresentation(true);presenter.setPrepareBeforeDeadline(true);presenter.setMotionReference(baseline,false);presenter.setFilteredScaling(false);
    bool ok=true;
    AudioReadRecovery audioRecovery;
    int64_t position=startPosition;unsigned interactiveHeight=startHeight;bool finished=false,recoveredDecode=false;PlaybackSourceCache sources;DirectRefresh background;VodAdaptation adaptation;int previousSlot=-1;
#ifndef PSTUBE_HTTP_HOST
    std::string formatSwitchMaster;YouTubeSelection formatSwitchSource;
#else
    (void)knownLive;
#endif
#ifdef PSTUBE_NATIVE_BETA_UI
    bool continuingWindow=false;
#endif
    bool recovering=false;
    int64_t nextSeekFrom=-1;
    for(unsigned pass=baseline?0:2;pass<(baseline?26u:256u) && ok;++pass){unsigned ceiling=pass==0?1440:pass==1?2160:interactiveHeight;unsigned seconds=pass==0?10:pass==1?20:600;int64_t requested=pass<2?10000000:position;
        // Only the immediate seek pass can inherit a previously displayed frame.
        const int64_t seekFrom=std::exchange(nextSeekFrom,int64_t(-1));
#ifdef PSTUBE_NATIVE_BETA_UI
        if(!baseline && pass>2 && !continuingWindow && !presenter.beginLoading(500000)){
            ok=false;break;
        }
        continuingWindow=false;
#endif
        NativeFormats.ceiling=ceiling;
        unsigned slot=ceiling>1440?2:ceiling>1080?1:0;YouTubeSelection selection;bool reused=false;bool resolved=sources.acquire(selection,log,videoId,ceiling,reused,playlistId,&background);
        if(!resolved && pass>=2 && !recoveredDecode && previousSlot>=0 && sources.ready[previousSlot]){slot=static_cast<unsigned>(previousSlot);selection=sources.entries[slot];resolved=true;interactiveHeight=slot==2?2160:slot==1?1440:1080;log("youtube_quality_recovery keep_previous=1 requested_height=%u retained_height=%d",ceiling,selection.height);}
        const bool liveManifest=resolved && (!selection.liveUrl.empty());
        log("youtube_resolution_stage pass=%u id=%.11s requested_height=%u resolved=%d route=%s cached=%d selected_track_height=%d fps=%d seconds=%u",pass,videoId,ceiling,resolved,!resolved?"unavailable":liveManifest?"live_manifest":selection.vodSegments.sabr.itag?"vod_segments":"seekable",reused,liveManifest?0:selection.height,selection.fps,seconds);
        if(sources.alternateCeiling && resolved && !reused && selection.videoItag!=sources.preferredItag && NativeFormats.choice.automatic())
            NativeFormats.notice="Stream interrupted. Switched to "+std::to_string(selection.height)+"p.";
        if(!resolved){log("youtube_start_failed stage=player_response height=%u",ceiling);ok=false;break;}
        NativeBroadcast=smarttube::BroadcastState::Unknown;
        if(baseline && selection.height!=static_cast<int>(ceiling)){log("youtube_resolution_unavailable requested_height=%u no_silent_fallback=1",ceiling);ok=false;break;}
        log("youtube_seek_session pass=%u requested_us=%lld duration_seconds=%u direction=%s fresh_session=1",pass,(long long)requested,seconds,pass>=2?"free_control":"baseline");
        if(!pass)ok=probeYouTubeAudio(selection,log,clockUs,true);
        OpeningSponsor opening(log);
        #ifndef PSTUBE_HTTP_HOST
        if(!baseline){
            updateNativeStoryboard(selection);
            if(!liveManifest){
                const uint64_t begin=clockUs();
                prepareNativeServices(api,selection,log,requested,preparation,&opening);
                log("native_startup_services elapsed_us=%llu",(unsigned long long)(clockUs()-begin));
            }
        }
#endif
#ifndef PSTUBE_HTTP_HOST
        if(liveManifest){
            NativeLiveRequestedCeiling=ceiling;
            log("native_live_request_screen width=%u height=%u ceiling=%u known_live=%d",NativeLiveScreen.width,NativeLiveScreen.height,ceiling,knownLive);
            int liveAction=0;auto original=selection;
            LiveSourceLookup lookup{selection,log,{},false};
            pthread_t reader{};
            const auto* attributes=nativeWorkerAttributes.get();
            uint64_t lookupStart=clockUs();
            bool switching=!formatSwitchMaster.empty() && formatSwitchSource.metadata.id==videoId;
            bool parallel=!switching && !baseline && attributes && pthread_create(&reader,attributes,LiveSourceLookup::run,&lookup)==0;
            if(!baseline)prepareNativeServices(api,original,log,requested,nullptr,nullptr);
            uint64_t metadataDone=clockUs();
            if(parallel)pthread_join(reader,nullptr);
            else if(switching){
                selection=std::move(formatSwitchSource);
                lookup.master.swap(formatSwitchMaster);
                formatSwitchMaster.clear();
            }else LiveSourceLookup::run(&lookup);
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
            LiveTrackRecheck recheck(selection.liveInventoryRequest,selection.metadata.id,reloadLiveTracks,log,selection.liveInventoryConnection);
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
                        if(!recheck.upgradedPlaylistOrigin.empty())playlistSource.liveUrl=std::move(recheck.upgradedPlaylistOrigin);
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
                    if(!result && !liveAction && !NativeFormats.choice.automatic() && NativeLiveVerificationStatus<2){
                        NativeFormats.fallback("Selected format stopped. Using Automatic.");
                        result=playNativeLive(api,presenter,source,log,clockUs,liveAction,master,adaptive,&interrupted,nullptr,
                            refreshedQuality?nullptr:&upgraded,&NativeLiveRequestedCeiling,false,&recheck);
                        totalWatched+=NativeLiveWatchedUs;
                    }
                    if(result || (source.adaptiveLive.sabr.itag && !NativeLiveWatchedUs) || !recovery.retry(interrupted,liveAction,NativeLiveWatchedUs))break;
                    log("native_live_restart reason=transport_or_timeline attempt=%u height=%d",recovery.shortRetries,source.height);
                }while(true);
                return result;
            };
            bool triedAdaptive=false;
            {
                ok=play(selection,&chosenMaster,&triedAdaptive);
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
            }
            interactiveHeight=NativeLiveRequestedCeiling;
            NativeLiveWatchedUs=totalWatched;
            if(NativeLiveWatchedUs>0){
                NativeHistoryPositionUs=NativeLivePositionUs;NativeHistoryPlayedUs=NativeLiveWatchedUs;
                NativeHistoryStartUs=std::max<int64_t>(0,NativeLivePositionUs-NativeLiveWatchedUs);
            }
            if(resumePosition)*resumePosition=0;
            if(ok && liveAction==6 && NativeFeatureHandler){int outcome=NativeFeatureHandler(NativeFeatureContext,NativeFeatureDestination);NativeFeatureDestination=0;if(outcome<0){ok=false;break;}if(outcome==1){finished=true;break;}continue;}
            if(ok && liveAction==4){
                if(!refreshedQuality && chosenOrigin==selection.liveUrl && !chosenMaster.empty()){
                    formatSwitchSource=selection;
                    formatSwitchMaster=std::move(chosenMaster);
                }
                if(NativeQualityDestination)interactiveHeight=NativeQualityDestination;NativeQualityDestination=0;continue;}finished=ok;break;}
#endif
        if(!NativeFormats.choice.automatic() || !reused)adaptation.reset();
        if(adaptation.selected){
            for(const auto& track:selection.fileTracks)if(track.format.id==adaptation.selected){
                selectFileTrack(selection,track);
                break;
            }
        }
        adaptation.pending=0;
        NativeFormats.rows.clear();
        if(selection.vodSegments.sabr.itag)NativeFormats.add(liveFormat(selection.vodSegments));
        for(const auto& track:selection.fileTracks){
            NativeFormats.add(track.format);
            if(track.format==NativeFormats.choice){
                selectFileTrack(selection,track);
            }
        }
        if(!NativeFormats.choice.automatic() && std::find(NativeFormats.rows.begin(),NativeFormats.rows.end(),NativeFormats.choice)==NativeFormats.rows.end())
            NativeFormats.fallback("Requested format unavailable. Using Automatic.");
        for(const auto& row:NativeFormats.rows)if(int(row.id)==selection.videoItag)NativeFormats.playing=row;
        NativePacketArena arena(api,log);if(ok && pass)ok=arena.open();
#ifndef PSTUBE_HTTP_HOST
        updateNativeStoryboard(selection);presenter.configurePlayerUi(pass>=2,requested,selection.height,selection.fps,seconds);
#endif
        sources.observePlayback(NativeHistoryPlayedUs);
        VodRefusal refused;
        VideoDenial videoDenial=VideoDenial::None;
        bool stopped=false,retryLower=false,mediaEnded=false;int64_t restart=-1,lastPresented=-1;int action=0,audioReadError=0;
        const bool arenaReady=ok;
        if(ok)ok=probeMovingYouTubeVideo(api,presenter,selection,log,clockUs,requested,true,seconds,true,true,0,true,false,pass==1,0,true,true,0,&stopped,false,pass>=2,&restart,&action,&lastPresented,&retryLower,nullptr,&mediaEnded,&audioReadError,&videoDenial,baseline?nullptr:&adaptation,
            baseline || sources.refreshUsed || selection.vodSegments.sabr.itag?nullptr:&background,ceiling,playlistId,preparation,&opening,&refused);
        bool arenaClosed=!pass || arena.close();ok=arenaClosed && ok;
#ifdef PSTUBE_NATIVE_BETA_UI
        if(!baseline && !ok && arenaClosed && videoDenial==VideoDenial::CanRefresh &&
           !presenter.beginLoading(500000))break;
#endif
        if(!background.finish(ok || !arenaClosed || videoDenial!=VideoDenial::CanRefresh)){
            log("vod_background_refresh join_failed=1");ok=false;break;
        }
        if(recovering){
            log("vod_recovery_result presented=%d requested_us=%lld last_us=%lld height=%d segmented=%d ended=%d stopped=%d",
                lastPresented>=0,(long long)requested,(long long)lastPresented,selection.height,
                selection.vodSegments.sabr.itag!=0,mediaEnded,stopped);
            recovering=false;
        }
        if(!ok && !baseline)log("native_attempt_failure pass=%u cached=%d arena_ready=%d arena_closed=%d audio_rc=%d denial=%d lower_eligible=%d stopped=%d",
            pass,reused,arenaReady,arenaClosed,audioReadError,int(videoDenial),retryLower,stopped);
        if(resumePosition && lastPresented>=0)*resumePosition=mediaEnded?0:lastPresented;
#ifndef PSTUBE_HTTP_HOST
        if(ok && mediaEnded)NativePlaybackCompleted=true;
#endif
        if(videoDenial==VideoDenial::Verification)break;
        if(!baseline && !ok && videoDenial!=VideoDenial::None){
            sources.observePlayback(NativeHistoryPlayedUs);
            if(pass+1<256 && sources.requestRefresh(videoDenial,selection,stopped,arenaClosed,lastPresented,
                    position,NativeFormats.choice.automatic(),refused,NativeHistoryPlayedUs,reused?seekFrom:-1)){
                adaptation.reset();
                previousSlot=-1;
                NativePlaybackError.clear();
                recovering=true;
                if(reused && seekFrom>=0 && videoDenial==VideoDenial::BeforePlayback)
                    log("vod_seek_refresh from_us=%lld target_us=%lld video=%d audio=%d",
                        (long long)seekFrom,(long long)position,refused.video,refused.audio);
                log("youtube_direct_refresh status=403 attempt=%u resume_us=%lld height=%d startup=%d account_media=%d",
                    sources.refreshCount,(long long)position,selection.height,sources.reload.beforePlayback,selection.accountMedia);
                ok=true;
                continue;
            }
            if(!refused.audio && pass+1<256 && sources.tryLowerReplacement(videoDenial,selection,slot,stopped,arenaClosed,
                                                        lastPresented,position,NativeFormats.choice.automatic(),log)){
                previousSlot=-1;
                adaptation.reset();
                NativePlaybackError.clear();
                recovering=true;
                NativeFormats.notice="Stream interrupted. Switched to "+std::to_string(sources.entries[slot].height)+"p.";
                ok=true;
                continue;
            }
            log("youtube_direct_refresh status=403 result=stopped used=%d denial=%d last_pts_us=%lld",
                sources.refreshUsed,int(videoDenial),(long long)lastPresented);
            NativePlaybackError="YouTube refused the video stream (HTTP 403). Try again later.";
            break;
        }
        if(!baseline && !ok && pass+1<256 && audioReadError==AVERROR(ENOMEM)){
            if(audioRecovery.take(audioReadError,stopped,arenaClosed,lastPresented,position)){
                log("youtube_audio_read_restart reason=memory position_us=%lld cached_source=1",(long long)position);
                NativePlaybackError.clear();
                ok=true;
                continue;
            }
            NativePlaybackError="Audio ran out of memory. Resume the video to try again.";
            break;
        }
        if(pass>=2 && !ok && arenaClosed && !NativeFormats.choice.automatic()){
            NativeFormats.fallback("Selected format stopped. Using Automatic.");
            position=lastPresented>=0?lastPresented:requested;ok=true;continue;
        }
        if(pass>=2 && !ok && selection.hdr10 && !NativeHdrFailedForVideo && NativeHdrEligible && arenaClosed){
            NativeHdrFailedForVideo=true;for(auto& ready:sources.ready)ready=false;previousSlot=-1;position=lastPresented>=0?lastPresented:requested;ok=true;log("native_hdr_retry_sdr=1");continue;
        }
        if(pass>=2 && !ok && retryLower && arenaClosed && selection.height>1440 && !recoveredDecode){recoveredDecode=true;position=lastPresented>=0?lastPresented:requested;interactiveHeight=1440;ok=true;log("youtube_decode_recovery requested_height=1440 resume_us=%lld failed_height=%d cleanup_complete=1 retry=1",(long long)position,selection.height);continue;}
        if(ok)previousSlot=static_cast<int>(slot);
        if(pass>=2){
            log("youtube_interactive_session pass=%u action=%d stopped=%d restart_us=%lld height=%u ok=%d",pass,action,stopped,(long long)restart,ceiling,ok);
            if(ok && !stopped && !mediaEnded && lastPresented>=0 && pass+1<(baseline?26u:256u)){position=restart>lastPresented?restart:lastPresented+1000000/std::max(1,selection.fps);log("youtube_window_continue next_us=%lld memory_reused=0 bounded_window=1",(long long)position);
#ifdef PSTUBE_NATIVE_BETA_UI
                continuingWindow=true;
#endif
                continue;
            }
            if(ok && (!stopped || action==1)){finished=true;break;}
            #ifndef PSTUBE_HTTP_HOST
            if(ok && action==6 && NativeFeatureHandler){int outcome=NativeFeatureHandler(NativeFeatureContext,NativeFeatureDestination);NativeFeatureDestination=0;if(outcome<0){ok=false;break;}if(outcome==1){finished=true;break;}}
#endif
            ok=ok && action>=2 && action<=6 && action!=5 && restart>=0;
            if(ok && action==4 && adaptation.pending){
                position=restart;
                adaptation.selected=adaptation.pending;
                adaptation.switchedAt=clockUs();
                for(const auto& track:selection.fileTracks)if(track.format.id==adaptation.selected)
                    NativeFormats.notice="Slow connection. Switched to "+std::to_string(track.format.height)+"p.";
                continue;
            }
            if(action==4)adaptation.reset();
            if(ok && (action==2 || action==3) && !selection.vodSegments.sabr.itag)
                nextSeekFrom=lastPresented;
            if(ok){position=restart;if(action==4 && NativeHdrChanged){NativeHdrChanged=false;NativeHdrFailedForVideo=false;for(auto& cached:sources.ready)cached=false;previousSlot=-1;}else if(action==4){interactiveHeight=NativeQualityDestination?NativeQualityDestination:slot==2?1440:slot==1?2160:1440;NativeQualityDestination=0;}}
            if(pass==25 && ok){log("youtube_interactive_session_limit reached=1 clean_exit=1");finished=true;}
        }
        if(ok && pass==1){
            const char* prefix=PSTUBE_LOGS "/";
            char from[128],to[128];for(const char* suffix:{"source.ivf","pictures.bin"}){snprintf(from,sizeof(from),"%spstube-react-native-v200-%s",prefix,suffix);snprintf(to,sizeof(to),"%spstube-react-native-v200-first-%s",prefix,suffix);int rc=rename(from,to);log("youtube_repeat_audit_preserved rc=%d file=%s",rc,suffix);if(rc)ok=false;}
        }
        log("youtube_resolution_stage_result pass=%u height=%d fps=%d ok=%d",pass,selection.height,selection.fps,ok);
    }
    ok=ok && finished;
#ifndef PSTUBE_HTTP_HOST
    presenter.configurePlayerUi(false,0,0,0,0);
#endif
    presenter.setMotionReference(false,false);presenter.setPrepareBeforeDeadline(false);
    if(!ok && !baseline)log("native_session_failure height=%u position_us=%lld decode_retried=%d refresh_used=%d specific_message=%d",
        interactiveHeight,(long long)position,recoveredDecode,sources.refreshUsed,!NativePlaybackError.empty());
    log("youtube_native_milestone_result ok=%d",ok);return ok;
}
}
