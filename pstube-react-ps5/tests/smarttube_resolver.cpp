#include "../src/shared/core.h"
#include <atomic>
#include <cassert>
#include <curl/curl.h>
#include <fstream>
#include <iterator>
#include <set>
#include <memory>
#include "../experimental/native-decoder/native_hdr10.h"

namespace pstube_native {
using Log=void(*)(const char*,...);
static void quiet(const char*,...){}
static unsigned guestPages=0;
static CURL* currentLookup=nullptr;
static std::vector<std::string> replies;
static std::vector<smarttube::Request> requests;
static bool ytFetch(const smarttube::Request& req,std::string&,Log,std::atomic<bool>*,size_t limit,
                    curl_write_callback writer,void* context,long,CURLSH* session=nullptr,
                    CURL* =nullptr,bool=false,void* =nullptr,void* =nullptr,long* status=nullptr,bool* =nullptr,CURL* connection=nullptr){
    std::string body;
    if(req.httpGet){
        assert(req.url=="https://www.youtube.com/tv" && req.authorization.empty());
        if(!session)++guestPages;
        body=session?R"({"INNERTUBE_CLIENT_VERSION":"7.20261201","STS":20781,"VISITOR_DATA":"account-page"})":
                     R"({"INNERTUBE_CLIENT_VERSION":"7.20261201","STS":20780,"VISITOR_DATA":"guest-page"})";
    }else{
        assert(req.url=="https://www.youtube.com/youtubei/v1/player" && status);
        assert(req.authorization.empty()==(session==nullptr));
        assert((connection!=nullptr)==req.authorization.empty());
        if(requests.empty())currentLookup=nullptr;
        if(connection){
            if(currentLookup)assert(currentLookup==connection);
            currentLookup=connection;
        }
        assert(requests.size()<replies.size());
        body=replies[requests.size()];
        requests.push_back(req);
        *status=200;
    }
    assert(body.size()<=limit);
    for(size_t i=0;i<body.size();i+=97){
        auto n=std::min<size_t>(97,body.size()-i);
        if(writer(body.data()+i,1,n,context)!=n)return false;
    }
    return true;
}
}
#include "../experimental/native-decoder/playback_source_cache.h"

int main(int argc,char** argv){
    using namespace pstube_native;
    assert(argc==3);
    YouTubeSelection result;
    const char* id="9Umm2MAKsMc";
    for(int i=1;i<argc;++i){
        std::ifstream source(argv[i]);
        assert(source);
        std::string response((std::istreambuf_iterator<char>(source)),{});
        requests.clear();
        GuestPlayback={};
        replies={R"({"playabilityStatus":{"status":"OK"},"videoDetails":{"videoId":"9Umm2MAKsMc"}})",response};
        assert(resolveYouTube(result,quiet,id,1440,"PL-test"));
        assert(requests.size()==2 && requests[0].clientNumber=="7" && requests[1].clientNumber=="101");
        assert(result.metadata.id==id && result.videoItag && result.audioItag && result.height<=1440);
        assert(result.vodSegments.sabr.itag && result.vodSegments.sabr.client==101);
        smarttube::Json first,second;std::string error;
        assert(smarttube::parseJson(requests[0].body,first,error) && smarttube::parseJson(requests[1].body,second,error));
        assert(first.string("cpn").size()==16 && second.string("cpn").size()==16 && first.string("cpn")!=second.string("cpn"));
        assert(second.string("playlistId")=="PL-test");
    }
    requests.clear();
    replies={R"({"playabilityStatus":{"status":"OK"},"videoDetails":{"videoId":"9Umm2MAKsMc"},"streamingData":{"adaptiveFormats":[
        {"itag":248,"width":1920,"height":1080,"fps":30,"mimeType":"video/webm; codecs=\"vp9\"","url":"https://media.googlevideo.com/v","contentLength":"12345"},
        {"itag":140,"mimeType":"audio/mp4; codecs=\"mp4a.40.2\"","url":"https://media.googlevideo.com/a","contentLength":"456"}
    ]}})"};
    assert(resolveYouTube(result,quiet,id,1080));
    assert(requests.size()==1 && requests.front().clientNumber=="101");
    assert(result.videoBytes==12345 && result.audioBytes==456 && result.height==1080);
    assert(!result.vodSegments.sabr.itag && result.fileTracks.size()==1);
    const auto direct=replies[0];
    const std::string reload=R"({"playabilityStatus":{"status":"UNPLAYABLE","reason":"The page needs to be reloaded."}})";
    const std::string challenge=R"({"playabilityStatus":{"status":"LOGIN_REQUIRED","reason":"Sign in to confirm you’re not a bot"}})";
    const std::string protectedPair=R"({"playabilityStatus":{"status":"OK"},"responseContext":{"visitorData":"account-player","loggedOut":false},
        "videoDetails":{"videoId":"9Umm2MAKsMc"},"streamingData":{"adaptiveFormats":[
        {"itag":248,"width":1920,"height":1080,"fps":30,"mimeType":"video/webm; codecs=\"vp9\"","url":"https://media.googlevideo.com/v?n=abc","contentLength":"12345"},
        {"itag":140,"mimeType":"audio/mp4; codecs=\"mp4a.40.2\"","url":"https://media.googlevideo.com/a?x=1&n=abc","contentLength":"456"}
    ]}})";
    const auto publicPair=std::string(R"({"responseContext":{"visitorData":"public-player"},"playbackTracking":{"videostatsPlaybackUrl":{"baseUrl":"public-record"},"videostatsWatchtimeUrl":{"baseUrl":"public-time"}},)")+direct.substr(1);
    // Reproduce the PS5 run within the five-minute page cache lifetime.
    const auto guestVisitor=activeTvVisitor();
    assert(!guestVisitor.empty());
    auto pages=guestPages;
    resetTvPlaybackSession();
    NativeAccessToken="fixture";
    for(int cold=0;cold<2;++cold){
        if(cold)GuestPlayback={}; // Also cover an app launched already signed in.
        requests.clear();replies={reload,protectedPair,publicPair};
        assert(resolveYouTube(result,quiet,id,1080,"PL-private"));
        assert(requests.size()==3 && result.videoItag==248 && result.audioItag==140);
        assert(result.historyPlaybackUrl.empty() && result.historyWatchUrl.empty());
        for(unsigned i=0;i<2;++i){
            assert(requests[i].authorization=="Bearer fixture" && requests[i].visitorData=="account-page");
            assert(requests[i].body.find("PL-private")!=std::string::npos);
        }
        const auto& media=requests[2];
        assert(media.authorization.empty() && media.clientNumber=="101");
        assert(media.visitorData==(cold?"guest-page":guestVisitor));
        assert(media.body.find("playlistId")==std::string::npos && media.body.find("account-")==std::string::npos);
        smarttube::Json tv,publicBody;std::string error;
        assert(smarttube::parseJson(requests[0].body,tv,error) && smarttube::parseJson(media.body,publicBody,error));
        smarttube::Json secondTv;
        assert(smarttube::parseJson(requests[1].body,secondTv,error));
        assert(tv.string("cpn").size()==16 && secondTv.string("cpn").size()==16);
        assert(tv.string("cpn")!=secondTv.string("cpn") && tv.string("cpn")!=publicBody.string("cpn"));
        assert(guestPages==pages+unsigned(cold) && activeTvVisitor()=="account-player" && NativeAccessToken=="fixture");
    }
    requests.clear();replies={reload,protectedPair,challenge};
    assert(!resolveYouTube(result,quiet,id) && requests.size()==3);
    assert(NativePlaybackError.find("human verification")!=std::string::npos);
    requests.clear();replies={reload,challenge};
    assert(!resolveYouTube(result,quiet,id) && requests.size()==2);
    assert(requests.back().authorization=="Bearer fixture");
    resetTvPlaybackSession();
    NativeAccessToken.clear();
    requests.clear();replies={direct};
    assert(resolveYouTube(result,quiet,id,1080) && requests.size()==1);
    assert(requests[0].clientNumber=="101" && requests[0].visitorData=="public-player" && guestPages==pages+1);
    assert(requests[0].authorization.empty() && AccountPlayback.visitor.empty());
    NativeAccessToken="fixture";
    for(const auto* denied:{R"({"playabilityStatus":{"status":"LOGIN_REQUIRED"}})",
                            R"({"playabilityStatus":{"status":"OK"},"videoDetails":{"videoId":"abcdefghijk"}})",
                            R"({"playabilityStatus":{"status":"OK"},"videoDetails":{"videoId":"9Umm2MAKsMc"},"responseContext":{"loggedOut":true}})",
                            R"({"playabilityStatus":)"}){
        requests.clear();replies={denied};
        assert(!resolveYouTube(result,quiet,id));
        assert(requests.size()==1 && requests.front().authorization=="Bearer fixture");
        assert(result.metadata.id.empty() && !NativePlaybackError.empty());
    }
    requests.clear();
    replies={R"({"playabilityStatus":{"status":"UNPLAYABLE","reason":"The page needs to be reloaded."}})",
             R"({"playabilityStatus":{"status":"OK"},"videoDetails":{"videoId":"9Umm2MAKsMc","isLive":true},"streamingData":{"hlsManifestUrl":"https://manifest.googlevideo.com/test"}})"};
    assert(resolveYouTube(result,quiet,id) && requests.size()==2 && !result.liveUrl.empty());
    assert(requests[1].clientVersion.find("5.")==0 && requests[1].authorization=="Bearer fixture");
    puts("PASS: SmartTube player fixtures, segmented audio/video, signed live, isolated Guest/account/Guest transitions, client order and viewer checks");
    // A delivery refusal must never reuse an old response, even after seeking
    // or changing the quality ceiling. A new lookup uses the same viewer.
    NativeAccessToken.clear();
    resetTvPlaybackSession();
    GuestPlayback={};
    PlaybackSourceCache cache;
    bool reused=false;
    requests.clear();
    replies={direct,direct};
    assert(cache.acquire(result,quiet,id,1080,reused) && !reused);
    assert(cache.acquire(result,quiet,id,2160,reused) && !reused);
    assert(cache.acquire(result,quiet,id,2160,reused) && reused && requests.size()==2);
    const auto original=result;
    int64_t position=0;
    const auto refresh=VideoDenial::CanRefresh;
    assert(!cache.requestRefresh(VideoDenial::None,result,false,true,34034000,position));
    assert(!cache.requestRefresh(VideoDenial::Forbidden,result,false,true,34034000,position));
    assert(!cache.requestRefresh(refresh,result,true,true,34034000,position));
    assert(!cache.requestRefresh(refresh,result,false,false,34034000,position));
    assert(!cache.requestRefresh(refresh,result,false,true,-1,position));
    result.liveUrl="live";
    assert(!cache.requestRefresh(refresh,result,false,true,34034000,position));
    result=original;
    result.vodSegments.sabr.itag=248;
    assert(!cache.requestRefresh(refresh,result,false,true,34034000,position));
    result=original;
    assert(position==0 && cache.ready[0] && cache.ready[2]);
    assert(cache.requestRefresh(refresh,result,false,true,34034000,position));
    assert(position==34034000 && !cache.ready[0] && !cache.ready[1] && !cache.ready[2]);
    std::string updated=direct;
    updated.insert(updated.find("/v\"")+2,"-fresh");
    updated.insert(updated.find("/a\"")+2,"-fresh");
    updated.insert(updated.find("[")+1,R"({"itag":271,"width":2560,"height":1440,"fps":30,"mimeType":"video/webm; codecs=\"vp9\"","url":"https://media.googlevideo.com/higher","contentLength":"23456"},)");
    replies.push_back(updated);
    assert(cache.acquire(result,quiet,id,2160,reused,"PL-test") && !reused);
    assert(requests.size()==3 && requests.back().body.find("PL-test")!=std::string::npos);
    assert(result.videoItag==248 && result.height==1080 && result.fileTracks.size()==2);
    assert(result.videoUrl==original.videoUrl+"-fresh" && result.audioUrl==original.audioUrl+"-fresh");
    assert(cache.acquire(result,quiet,id,2160,reused) && reused && requests.size()==3);
    assert(!cache.requestRefresh(refresh,result,false,true,45000000,position) && position==34034000);
    // opt8: 2160p refused at 57.475 s, then 1440p refused at 57.558 s.
    for(bool starting:{false,true}){
        PlaybackSourceCache recovery;
        auto failed=original;
        failed.videoItag=313;failed.height=2160;
        int64_t at=0;
        requests.clear();replies={updated};
        assert(recovery.requestRefresh(refresh,failed,false,true,57475000,at,true));
        YouTubeSelection fresh;
        assert(recovery.acquire(fresh,quiet,id,2160,reused) && !reused && fresh.videoItag==271);
        auto check=[&](VideoDenial why,int64_t last,bool automatic=true,bool stopped=false,bool closed=true){
            return recovery.tryLowerReplacement(why,fresh,2,stopped,closed,last,at,automatic,quiet);
        };
        assert(!check(refresh,58500000) && !check(refresh,57558000,false));
        assert(!check(refresh,57558000,true,true) && !check(refresh,57558000,true,false,false));
        assert(!check(VideoDenial::Forbidden,57558000));
        fresh.accountMedia=true;
        assert(!check(refresh,57558000));
        fresh.accountMedia=false;
        auto stale=recovery;
        auto expired=fresh;
        for(auto& t:expired.fileTracks)if(t.format.id==248)t.url+="?expire=1";
        assert(!stale.tryLowerReplacement(refresh,expired,2,false,true,57558000,at,true,quiet));
        assert(at==57475000);
        assert(starting?check(VideoDenial::BeforePlayback,-1):check(refresh,57558000));
        assert(at==(starting?57475000:57558000) && !check(refresh,57558000));
        YouTubeSelection finalTrack;
        assert(recovery.acquire(finalTrack,quiet,id,2160,reused) && reused);
        assert(finalTrack.videoItag==248 && finalTrack.fileTracks.size()==1);
        assert(finalTrack.audioUrl==fresh.audioUrl && finalTrack.accountMedia==fresh.accountMedia);
        assert(!recovery.requestRefresh(refresh,finalTrack,false,true,57600000,at,true));
        assert(!recovery.tryLowerReplacement(refresh,finalTrack,2,false,true,57600000,at,true,quiet));
        assert(requests.size()==1);
    }
    puts("PASS: opt8 immediate alternate denial, one cached lower track, no extra request or retry loop");
    // Replay opt4's first refusal. Automatic may change tracks only within
    // the new offer. A repeated refusal must stop without another lookup.
    {
        auto offer=updated;
        offer.insert(offer.find("[")+1,R"({"itag":247,"width":1280,"height":720,"fps":30,"mimeType":"video/webm; codecs=\"vp9\"","url":"https://media.googlevideo.com/lower","contentLength":"12345"},)");
        for(bool automatic:{false,true}){
            PlaybackSourceCache recovery;
            int64_t at=0;
            auto failed=original;
            failed.videoItag=303;
            auto revised=offer;
            revised.replace(revised.find("248"),3,"303");
            requests.clear();replies={revised};
            assert(recovery.requestRefresh(refresh,failed,false,true,36460000,at,automatic));
            YouTubeSelection replacement;
            assert(recovery.acquire(replacement,quiet,id,2160,reused) && !reused);
            assert(replacement.videoItag==(automatic?247:303) && at==36460000);
            assert(replacement.height==(automatic?720:1080) && replacement.audioUrl==failed.audioUrl+"-fresh");
            assert(!recovery.requestRefresh(refresh,replacement,false,true,38460000,at,automatic));
            assert(requests.size()==1);
        }
        for(bool automatic:{true,false})for(int64_t seek:{0LL,253120000LL}){
            PlaybackSourceCache recovery;
            auto at=seek;
            requests.clear();replies={offer};
            assert(recovery.requestRefresh(VideoDenial::BeforePlayback,original,false,true,-1,at,automatic));
            YouTubeSelection replacement;
            assert(recovery.acquire(replacement,quiet,id,2160,reused));
            assert(replacement.videoItag==(automatic && seek?247:original.videoItag));
            assert(at==seek && !recovery.requestRefresh(VideoDenial::BeforePlayback,replacement,false,true,-1,at,automatic));
            assert(requests.size()==1);
        }
        // RC2: an already-playing public 1080p file was refused while finding
        // the keyframe for 4:28.333. The same time can also be a cold resume.
        for(bool afterSeek:{true,false})for(bool automatic:{true,false}){
            constexpr int64_t origin=8333000,target=268333000;
            NativeAccessToken="fixture";
            PlaybackSourceCache recovery;
            YouTubeSelection playing;
            requests.clear();replies={reload,protectedPair,direct};
            assert(recovery.acquire(playing,quiet,id,2160,reused,"PL-private") && !reused);
            assert(playing.issuer==smarttube::VisionOS && !playing.accountMedia);
            assert(recovery.acquire(playing,quiet,id,2160,reused,"PL-private") && reused);
            int64_t position=target;
            VodRefusal video{true,false};
            auto why=video.classify(false,false,true,false,-1);
            assert(recovery.requestRefresh(why,playing,false,true,-1,position,automatic,video,
                                           afterSeek?origin:0,afterSeek?origin:-1));
            assert(position==target && !recovery.ready[2]);
            requests.clear();replies={reload,protectedPair,offer};
            YouTubeSelection next;
            assert(recovery.acquire(next,quiet,id,2160,reused,"PL-private") && !reused);
            assert(next.issuer==(afterSeek?smarttube::VisionOS:smarttube::WebSafari));
            assert(requests.size()==3 && !requests[0].authorization.empty() && !requests[1].authorization.empty());
            assert(!next.accountMedia && requests.back().authorization.empty());
            assert(requests.back().body.find("PL-private")==std::string::npos);
            assert(next.videoUrl!=playing.videoUrl && !next.vodSegments.sabr.itag);
            assert(next.videoItag==(automatic?247:248));
            assert(!recovery.requestRefresh(why,next,false,true,-1,position,automatic,video,origin,origin));
            assert(recovery.refreshCount==1 && position==target);
            NativeAccessToken.clear();
        }
        // Rewind to zero is still a seek if a picture was already displayed.
        for(bool linked:{false,true}){
            NativeAccessToken=linked?"fixture":"";
            PlaybackSourceCache recovery;
            auto playing=original;
            playing.issuer=smarttube::Tv;
            playing.accountMedia=linked;
            int64_t at=0;
            assert(recovery.requestRefresh(VideoDenial::BeforePlayback,playing,false,true,-1,at,
                                           true,{true,false},8333000,268333000));
            requests.clear();replies={offer};
            YouTubeSelection next;
            assert(recovery.acquire(next,quiet,id,2160,reused));
            assert(next.issuer==smarttube::Tv && next.accountMedia==linked && requests.size()==1);
            assert(next.height==720 && at==0);
            NativeAccessToken.clear();
        }
        puts("PASS: long seek at 268.333 s, cold resume, rewind to zero, viewer isolation and single retry");
        assert(nativeWorkerAttributes.prepare());
        for(bool cancel:{false,true}){
            DirectRefresh worker;
            requests.clear();replies={offer};
            NativePlaybackError="foreground";
            auto prior=NativeLastVideoInfo;
            auto visitor=GuestPlayback.visitor;
            worker.start(original,2160,{},quiet);
            worker.start(original,2160,{},quiet);
            assert(worker.finish(cancel));
            assert(NativePlaybackError=="foreground" && NativeLastVideoInfo.id==prior.id);
            assert(GuestPlayback.visitor==visitor);
            if(cancel){assert(!worker.available());continue;}
            assert(worker.available() && requests.size()==1);
            PlaybackSourceCache recovery;
            int64_t at=0;
            assert(recovery.requestRefresh(refresh,original,false,true,36460000,at,true));
            YouTubeSelection replacement;
            assert(recovery.acquire(replacement,quiet,id,2160,reused,{},&worker));
            assert(!worker.available() && requests.size()==1 && replacement.videoItag==247);
        }
        PlaybackSourceCache sameViewer;
        auto linked=original;
        linked.accountMedia=true;
        int64_t at=0;
        assert(sameViewer.requestRefresh(refresh,linked,false,true,36460000,at,true));
        requests.clear();replies={offer};
        YouTubeSelection guest;
        assert(!sameViewer.acquire(guest,quiet,id,2160,reused));
        PlaybackSourceCache segments;
        auto video=original;
        video.vodSegments.sabr.itag=248;
        video.vodSegments.url="https://media.googlevideo.com/segment";
        at=0;
        assert(!segments.requestRefresh(VideoDenial::SegmentStart,video,true,true,-1,at));
        assert(!segments.requestRefresh(VideoDenial::SegmentStart,video,false,false,-1,at));
        assert(!segments.requestRefresh(VideoDenial::SegmentStart,video,false,true,123,at));
        assert(segments.requestRefresh(VideoDenial::SegmentStart,video,false,true,-1,at));
        requests.clear();replies={offer};
        assert(segments.acquire(guest,quiet,id,2160,reused));
        assert(!guest.accountMedia && guest.videoBytes && guest.audioBytes && !guest.vodSegments.sabr.itag);
        video.accountMedia=true;
        PlaybackSourceCache signedSegments;
        assert(signedSegments.requestRefresh(VideoDenial::SegmentStart,video,false,true,-1,at));
        requests.clear();replies={offer};
        assert(!signedSegments.acquire(guest,quiet,id,2160,reused));
        puts("PASS: 36.46 s recovery, alternate 720p, manual quality, viewer isolation and bounded segment refresh");
    }
    // Reproduce the test1 failure at 64.20 s. The packet worker reported
    // success with buffered video when a later audio request was refused.
    {
        const VodRefusal both{true,true},audio{false,true},video{true,false};
        assert(both.safeAfterWorkers(true,false,true,true,0,true));
        assert(audio.safeAfterWorkers(true,false,true,true,0,true));
        assert(!audio.safeAfterWorkers(false,false,true,true,0,true));
        assert(!video.safeAfterWorkers(true,false,true,true,0,true));
        assert(video.safeAfterWorkers(false,false,true,true,0,true));
        assert(!both.safeAfterWorkers(true,false,false,true,0,true));
        assert(!both.safeAfterWorkers(true,false,true,false,0,true));
        assert(!both.safeAfterWorkers(true,false,true,true,0,false));
        assert(!both.safeAfterWorkers(true,false,true,true,-12,true));
        constexpr int64_t pos=64200000;
        assert(both.classify(false,true,true,true,pos)==VideoDenial::Forbidden);
        assert(both.classify(false,false,false,true,pos)==VideoDenial::Forbidden);
        assert(audio.classify(false,false,true,false,-1)==VideoDenial::BeforePlayback);
        assert(audio.classify(true,false,true,true,pos)==VideoDenial::SegmentPlaying);
        int64_t at=0;
        PlaybackSourceCache paired;
        requests.clear();replies={updated};
        DirectRefresh worker;
        worker.start(original,2160,{},quiet);
        assert(worker.finish(false) && worker.available());
        assert(paired.requestRefresh(both.classify(false,false,true,true,pos),original,false,true,pos,at,true,both,pos));
        YouTubeSelection newPair;
        assert(at==pos && paired.acquire(newPair,quiet,id,2160,reused,{},&worker));
        assert(newPair.audioUrl!=original.audioUrl && newPair.videoUrl!=original.videoUrl && requests.size()==1);
        paired.observePlayback(pos+59999999);
        assert(paired.refreshUsed && !paired.requestRefresh(refresh,newPair,false,true,pos+90000000,at));
        paired.observePlayback(pos+60000000);
        assert(!paired.refreshUsed);
        assert(paired.requestRefresh(refresh,newPair,false,true,pos+60000000,at,true,both,pos+60000000));
        requests.clear();replies={direct};
        assert(paired.acquire(newPair,quiet,id,2160,reused));
        paired.observePlayback(pos+120000000);
        assert(paired.requestRefresh(refresh,newPair,false,true,pos+120000000,at,true,both,pos+120000000));
        requests.clear();replies={updated};
        assert(paired.acquire(newPair,quiet,id,2160,reused));
        paired.observePlayback(pos+180000000);
        assert(paired.refreshUsed && paired.refreshCount==3);
        for(bool changed:{false,true}){
            auto onlyOne=direct;
            onlyOne.insert(onlyOne.find(changed?"/a\"":"/v\"")+2,"-new");
            PlaybackSourceCache audioOnly;
            at=73160000;
            assert(audioOnly.requestRefresh(VideoDenial::BeforePlayback,original,false,true,-1,at,true,audio));
            requests.clear();replies={onlyOne};
            assert(audioOnly.acquire(newPair,quiet,id,2160,reused)==changed && at==73160000);
            PlaybackSourceCache needBoth;
            assert(needBoth.requestRefresh(refresh,original,false,true,pos,at,true,both));
            requests.clear();replies={onlyOne};
            assert(!needBoth.acquire(newPair,quiet,id,2160,reused));
        }
        puts("PASS: paired 64.20 s refusal, audio-only seek, viewer, cleanup, fresh pair and recovery limits");
    }
    // Initial failure and interrupted playback use different profile ordering.
    // Verify that even a signed-in retry which requests another client stays
    // signed in and that verification is always terminal.
    for(bool linked:{false,true}){
        NativeAccessToken=linked?"fixture":"";
        auto linkedSource=original;
        linkedSource.issuer=smarttube::Tv;
        linkedSource.accountMedia=linked;
        for(bool early:{false,true}){
            int64_t resume=0;
            PlaybackSourceCache source;
            assert(source.requestRefresh(early?VideoDenial::BeforePlayback:refresh,linkedSource,
                   false,true,early?-1:64200000,resume));
            requests.clear();replies={updated};
            YouTubeSelection next;
            assert(source.acquire(next,quiet,id,2160,reused));
            assert(requests.size()==1 && next.accountMedia==linked);
            assert(next.issuer==(!early?smarttube::Tv:linked?smarttube::TvDowngraded:smarttube::VisionOS));
            assert(requests.front().authorization.empty()!=linked);
        }
        for(bool verification:{false,true}){
            if(!verification && !linked)continue;
            PlaybackSourceCache source;
            int64_t at=0;
            assert(!source.requestRefresh(VideoDenial::Verification,linkedSource,false,true,-1,at));
            assert(source.requestRefresh(VideoDenial::BeforePlayback,linkedSource,false,true,-1,at));
            requests.clear();replies={verification?challenge:reload};
            YouTubeSelection next;
            assert(!source.acquire(next,quiet,id,2160,reused) && requests.size()==1);
            if(verification)assert(NativePlaybackError.find("human verification")!=std::string::npos);
        }
    }
    NativeAccessToken.clear();
    puts("PASS: source ordering on startup and interruption, retained viewer, terminal verification and account-only retry");
    PlaybackSourceCache unchanged;
    assert(unchanged.requestRefresh(refresh,original,false,true,34034000,position));
    requests.clear();replies={direct};
    assert(!unchanged.acquire(result,quiet,id,2160,reused) && !unchanged.ready[2]);
    assert(NativePlaybackError.find("new video stream")!=std::string::npos);
    PlaybackSourceCache refused;
    NativeAccessToken="fixture";
    assert(refused.requestRefresh(refresh,original,false,true,34034000,position));
    requests.clear();replies={challenge};
    assert(!refused.acquire(result,quiet,id,2160,reused,"PL-private"));
    assert(requests.size()==1 && requests[0].authorization=="Bearer fixture");
    assert(NativePlaybackError.find("human verification")!=std::string::npos && !refused.ready[2]);
    assert(!mediaExpired("https://media.test/?x=expire=1",1800000000));
    assert(!mediaExpired("https://media.test/?expire=x",1800000000));
    assert(!mediaExpired("https://media.test/?expire=1800000010",1800000000));
    assert(mediaExpired("https://media.test/?x=4&expire=1800000000&n=abc",1800000000));
    NativeAccessToken.clear();
    PlaybackSourceCache fresh;
    requests.clear();replies={direct,updated};
    assert(fresh.acquire(result,quiet,id,1080,reused) && !reused);
    fresh.entries[0].audioUrl+="?expire=1000000000";
    assert(fresh.acquire(result,quiet,id,1080,reused) && !reused && requests.size()==2);
    assert(result.videoUrl==original.videoUrl+"-fresh");
    fresh.entries[0].fileTracks.back().url+="?expire=1000000000";
    fresh.discardExpired(1800000000,quiet);
    assert(!fresh.ready[0]);
    PlaybackSourceCache starting;
    int64_t resume=23000000;
    auto before=VideoDenial::BeforePlayback;
    assert(!starting.requestRefresh(before,original,true,true,-1,resume));
    assert(!starting.requestRefresh(before,original,false,false,-1,resume));
    assert(!starting.requestRefresh(before,original,false,true,0,resume));
    auto accountTime=AccountPlayback.cache.nextRefresh;
    assert(starting.requestRefresh(before,original,false,true,-1,resume));
    assert(resume==23000000 && GuestPlayback.cache.nextRefresh==0 && AccountPlayback.cache.nextRefresh==accountTime);
    requests.clear();replies={updated};
    assert(starting.acquire(result,quiet,id,1080,reused) && requests.size()==1 && result.videoUrl==original.videoUrl+"-fresh");
    assert(!starting.requestRefresh(before,result,false,true,-1,resume));
    puts("PASS: expiry of cached audio and alternative video, pre-frame 403, retained seek and single retry");
    puts("PASS: single direct stream refresh at 34.034 s, discarded stale URLs, held quality, stop and denial handling");

    // Multiple independent selections in the same app session. Model a run of
    // denials, then healthy playback, using local responses only.
    std::set<std::string> seen;
    for(unsigned index=0;index<120;++index){
        std::string nextId="ps5test"+std::to_string(1000+index);
        auto responseFor=[&](std::string body){
            body.replace(body.find(id),11,nextId);
            return body;
        };
        PlaybackSourceCache item;
        requests.clear();
        replies={responseFor(direct),responseFor(updated)};
        assert(item.acquire(result,quiet,nextId.c_str(),1080,reused) && !reused);
        assert(item.acquire(result,quiet,nextId.c_str(),1080,reused) && reused);
        assert(!item.refreshUsed && requests.size()==1);
        if(index>=60 && index<80){
            int64_t point=0;
            bool initial=index%2==0;
            assert(item.requestRefresh(initial?before:refresh,result,false,true,initial?-1:34034000,point));
            assert(point==(initial?0:34034000));
            assert(item.acquire(result,quiet,nextId.c_str(),1080,reused) && !reused && requests.size()==2);
            assert(!item.requestRefresh(refresh,result,false,true,45000000,point));
        }
        for(const auto& req:requests){
            smarttube::Json json;std::string error;
            assert(smarttube::parseJson(req.body,json,error) && json.string("videoId")==nextId);
            assert(json.string("cpn").size()==16 && seen.insert(json.string("cpn")).second);
        }
    }
    assert(seen.size()==140);
    puts("PASS: 120 mocked selections, 20 consecutive refreshes, unique request nonces and independent retry limits");
}
