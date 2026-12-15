#include "../src/shared/core.h"
#include <atomic>
#include <cassert>
#include <curl/curl.h>
#include <fstream>
#include <iterator>
#include <memory>
#include "../experimental/native-decoder/native_hdr10.h"

namespace pstube_native {
using Log=void(*)(const char*,...);
static void quiet(const char*,...){}
static unsigned guestPages=0;
static std::vector<std::string> replies;
static std::vector<smarttube::Request> requests;
static bool ytFetch(const smarttube::Request& req,std::string&,Log,std::atomic<bool>*,size_t limit,
                    curl_write_callback writer,void* context,long,CURLSH* session=nullptr,
                    CURL* =nullptr,bool=false,void* =nullptr,void* =nullptr,long* status=nullptr){
    std::string body;
    if(req.httpGet){
        assert(req.url=="https://www.youtube.com/tv" && req.authorization.empty());
        if(!session)++guestPages;
        body=session?R"({"INNERTUBE_CLIENT_VERSION":"7.20261201","STS":20781,"VISITOR_DATA":"account-page"})":
                     R"({"INNERTUBE_CLIENT_VERSION":"7.20261201","STS":20780,"VISITOR_DATA":"guest-page"})";
    }else{
        assert(req.url=="https://www.youtube.com/youtubei/v1/player" && status);
        assert(req.authorization.empty()==(session==nullptr));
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
        assert(first.string("cpn").size()==16 && first.string("cpn")==second.string("cpn"));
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
        assert(tv.string("cpn")!=publicBody.string("cpn"));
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
    puts("PASS: single direct stream refresh at 34.034 s, discarded stale URLs, held quality, stop and denial handling");
}
