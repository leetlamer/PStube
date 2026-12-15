#include "../src/shared/core.h"
#include <atomic>
#include <cassert>
#include <cstdio>
#include <curl/curl.h>
namespace pstube_native {
using Log=void(*)(const char*,...);
static int requests=0;
static bool offline=false;
static bool scriptUnavailable=false;
static bool consoleConfig=false,classicPage=false,configOnly=false;
static std::string scriptStamp="20780";
static std::string pageValue="issued_by_page%3D";
static std::string scriptPath="/s/player/test/tv.js";
static std::string pageVersion="7.20261206";
static CURLSH* expectedPageSession=nullptr;
static void quiet(const char*,...) {}
static bool ytFetch(const smarttube::Request& req,std::string&,Log,std::atomic<bool>*,
                    size_t,size_t (*write)(char*,size_t,size_t,void*),void* parser,long,CURLSH* session=nullptr){
    ++requests;
    assert(req.userAgent.find("Cobalt/")!=std::string::npos);
    assert(req.authorization.empty() && req.httpGet);
    assert(session==(req.url=="https://www.youtube.com/tv"?expectedPageSession:nullptr));
    if(offline)return false;
    std::string body;
    if(req.url=="https://www.youtube.com/tv")
        body=R"({"prefetch":"/s/player/unrelated/preview.js","INNERTUBE_CLIENT_VERSION":")"+pageVersion+
            R"(","jsUrl":")"+scriptPath+R"(","VISITOR_DATA":")"+pageValue+"\"}";
    else if(req.url=="https://www.youtube.com/tv_config?action_get_config=true&client=lb4&theme=cl"){
        assert(configOnly);
        body=R"({"WEB_PLAYER_CONTEXT_CONFIG_ID_LIVING_ROOM_WATCH":{"jsUrl":"\/s\/player\/classic\/tv.js"}})";
    }else {
        assert(req.url=="https://www.youtube.com"+scriptPath);
        if(scriptUnavailable)return false;
        body="var config={signatureTimestamp:"+scriptStamp+"};";
    }
    if(consoleConfig && req.url=="https://www.youtube.com/tv")body.insert(1,"\"STS\":20780,");
    if(classicPage && req.url=="https://www.youtube.com/tv")
        body=configOnly?"{}":R"({"player_url":"\/s\/player\/classic\/tv.js","visitorData":"issued\u003d"})";
    for(char c:body)assert(write(&c,1,1,parser)==1);
    return true;
}
}
#include "../experimental/native-decoder/tv_config_fetch.h"
int main(){
    using namespace pstube_native;
    assert(smarttube::youtubeWatchUrl("abc_DEF-123")=="https://www.youtube.com/watch?v=abc_DEF-123");
    for(const auto& id:{std::string(""),std::string("abc?def-123"),std::string("abc_DEF-1234"),std::string("abc\0def-123",11)})
        assert(smarttube::youtubeWatchUrl(id).empty());
    TvConfigCache cache;
    assert(cache.refresh(0,quiet) && requests==2);
    assert(!cache.refresh(20,quiet) && requests==2);
    using namespace smarttube;
    Json json;std::string error;
    PlaybackContext playback{cache.config.version,cache.config.timestamp,"playback-id-test",{3840,2160},"PL-test"};
    for(auto profile:{Tv,VisionOS,TvDowngraded,WebSafari,Ios}){
        auto request=videoInfoRequest("abcdefghijk",profile,"issued",playback);
        assert(request.url=="https://www.youtube.com/youtubei/v1/player");
        assert(parseJson(request.body,json,error));
        auto* client=json.get("context")->get("client");
        assert(client->string("clientVersion")==request.clientVersion);
        assert(client->string("clientName")==request.clientName && !request.clientNumber.empty());
        assert(client->string("userAgent")==request.userAgent && !request.userAgent.empty());
        assert(client->string("visitorData")==request.visitorData && request.visitorData=="issued");
        assert(client->string("acceptLanguage")=="en" && client->string("acceptRegion")=="US");
        assert(client->integer("screenHeightPoints")==2160 && client->integer("screenWidthPoints")==3840);
        assert(json.string("cpn")==playback.nonce && json.string("playlistId")=="PL-test");
        auto* context=json.get("playbackContext");
        assert(context->get("contentPlaybackContext")->integer("signatureTimestamp")==20780);
        assert(context->get("devicePlaybackCapabilities")->get("supportXhr")->text==(supportsAccount(profile)?"false":"true"));
        auto auth=videoInfoRequest("abcdefghijk",profile,"",playback,"token");
        if(supportsAccount(profile))assert(auth.authorization=="Bearer token");
        else assert(auth.url.empty() && auth.authorization.empty());
    }
    assert(videoInfoRequest("abcdefghijk",Tv,"bad\r\nheader").visitorData.empty());
    assert(videoInfoRequest("bad",Tv,"").url.empty());
    assert(videoInfoRequest("abcdefghijk",Tv,"",playback).clientVersion==pageVersion);
    auto search=searchRequest("a\"b");
    assert(parseJson(search.body,json,error) && json.string("query")=="a\"b");
    assert(json.get("context")->get("client")->get("tvAppInfo"));
    assert(parseJson(serviceRequest("guide",{}).body,json,error));
    VideoInfoService service;
    std::vector<Client> attempts;
    assert(service.firstPlayable(false,[&](Client c){
        attempts.push_back(c);return c==VisionOS?Lookup::Playable:Lookup::NextClient;
    }));
    assert((attempts==std::vector<Client>{Tv,VisionOS}));
    attempts.clear();
    assert(!service.firstPlayable(false,[&](Client c){attempts.push_back(c);return Lookup::Stop;}));
    assert((attempts==std::vector<Client>{VisionOS}));
    attempts.clear();
    assert(!service.firstPlayable(true,[&](Client c){attempts.push_back(c);return Lookup::NextClient;}));
    assert((attempts==std::vector<Client>{Tv,TvDowngraded,VisionOS,WebSafari,Ios}));
    using smarttube::viewerCheckFor;
    using smarttube::ViewerCheck;
    assert(viewerCheckFor("LOGIN_REQUIRED","Sign in to confirm your age")==ViewerCheck::Age);
    assert(viewerCheckFor("SIGN_IN_REQUIRED","Verify your age")==ViewerCheck::Age);
    for(auto check:{ViewerCheck::Age,ViewerCheck::SignIn,ViewerCheck::Human,ViewerCheck::Content,ViewerCheck::AccountPlayback}){
        assert(retryWithAccount(true,check));
        assert(!retryWithAccount(false,check));
    }
    assert(!retryWithAccount(true,ViewerCheck::None));
    assert(viewerCheckFor("AGE_CHECK_REQUIRED","")==ViewerCheck::Age);
    assert(viewerCheckFor("LOGIN_REQUIRED","Sign in to confirm you’re not a bot")==ViewerCheck::Human);
    assert(viewerCheckFor("LOGIN_REQUIRED","")==ViewerCheck::SignIn);
    assert(viewerCheckFor("CONTENT_CHECK_REQUIRED","")==ViewerCheck::Content);
    assert(viewerCheckFor("UNPLAYABLE","The page needs to be reloaded.")==ViewerCheck::None);
    smarttube::Json denial;
    assert(smarttube::parseJson(R"({"playabilityStatus":{"status":"UNPLAYABLE","reason":"The page needs to be reloaded.","errorScreen":{"playerErrorMessageRenderer":{"reason":{"simpleText":"The page needs to be reloaded."},"subreason":{"runs":[{"text":"Sign in to "},{"text":"confirm your age"}]}}}}})",denial,error));
    auto unavailable=smarttube::playerInfo(denial);
    assert(unavailable.playbackError()=="The page needs to be reloaded. Sign in to confirm your age");
    assert(viewerCheckFor(unavailable.status,unavailable.playbackError())==ViewerCheck::Age);
    assert(viewerCheckFor("OK","Sign in to confirm your age")==ViewerCheck::None);
    assert(smarttube::parseJson(R"({"playabilityStatus":{"status":"ERROR","errorScreen":{"playerErrorMessageRenderer":{"reason":{"simpleText":"Try later"}}}}})",denial,error));
    unavailable=smarttube::playerInfo(denial);
    assert(unavailable.playbackError()=="Try later" && unavailable.errorDetail.empty());
    assert(!unavailable.requiresClientUpdate());
    unavailable.reason="The page needs to be reloaded.";
    unavailable.errorDetail="Watch on the latest version of YouTube.";
    assert(unavailable.requiresClientUpdate());
    assert(requiresViewerAction("LOGIN_REQUIRED") && requiresViewerAction("CONTENT_CHECK_REQUIRED") && !requiresViewerAction("OK"));
    auto invalid=videoInfoRequest("abcdefghijk",VisionOS,"",{{},0,{},{99999,2160}});
    assert(invalid.body.find("screenHeightPoints")==std::string::npos);
    offline=true;
    assert(!cache.refresh(301,quiet) && requests==3 && cache.config.timestamp==20780);
    offline=false;
    PlaybackTvSession signedPlayback(true),otherPlayback(true),guest(false);
    assert(!guest.handle && otherPlayback.handle);
    expectedPageSession=signedPlayback.handle;
    assert(expectedPageSession);
    // An explicit reload with a fresh account cookie jar must replay the TV
    // request even when both public configuration values are unchanged.
    std::string visitor;
    pageValue=std::string(640,'a')+"%3D";
    assert(cache.refresh(302,quiet,expectedPageSession,&visitor) && requests==4 && visitor==pageValue);
    auto resumed=videoInfoRequest("abcdefghijk",Tv,visitor,playback);
    assert(smarttube::parseJson(resumed.body,json,error));
    assert(resumed.visitorData==pageValue && json.get("context")->get("client")->string("visitorData")==pageValue);
    offline=true;
    assert(!cache.refresh(303,quiet,expectedPageSession,&visitor) && requests==5 && visitor.empty());
    offline=false;
    for(const auto& invalidValue:{std::string(1025,'a'),std::string("bad header")}){
        pageValue=invalidValue;assert(cache.refresh(304,quiet,expectedPageSession,&visitor) && visitor.empty());
    }
    pageValue="new_session";
    assert(cache.refresh(305,quiet,expectedPageSession,&visitor) && visitor==pageValue);
    assert(!cache.refresh(306,quiet,nullptr,&visitor) && visitor.empty());
    scriptPath="/s/player/updated/tv.js";
    int before=requests;
    assert(cache.refresh(307,quiet,expectedPageSession,&visitor) && requests==before+2);
    assert(cache.config.script==scriptPath && cache.config.timestamp==20780);
    TvConfigCache cold;
    assert(cold.refresh(310,quiet,expectedPageSession,&visitor));
    assert(visitor==pageValue && cold.config.script==scriptPath);
    const auto lastGood=cold.config;
    pageVersion="7.20261208";scriptPath="/s/player/next/tv.js";scriptUnavailable=true;
    assert(cold.refresh(311,quiet,expectedPageSession,&visitor));
    assert(cold.config.version==lastGood.version && cold.config.script==lastGood.script &&
           cold.config.timestamp==lastGood.timestamp && cold.nextRefresh==341);
    scriptUnavailable=false;
    assert(cold.refresh(312,quiet,expectedPageSession,&visitor));
    assert(cold.config.version==pageVersion && cold.config.script==scriptPath);
    offline=true;
    assert(!cold.refresh(313,quiet,expectedPageSession,&visitor) && visitor.empty());
    offline=false;
    // Model a TV page publishing a default and a selected script with a different timestamp.
    consoleConfig=true;
    expectedPageSession=nullptr;
    scriptStamp="20780001";
    TvConfigCache console;
    assert(console.refresh(400,quiet));
    assert(console.config.timestamp==20780001 && console.config.version==pageVersion);
    playback.timestamp=console.config.timestamp;
    assert(videoInfoRequest("abcdefghijk",Tv,"",playback).body.find("20780001")!=std::string::npos);
    assert(videoInfoRequest("abcdefghijk",TvDowngraded,"",playback).body.find("20780001")==std::string::npos);
    before=requests;
    assert(!console.refresh(401,quiet) && before==requests);
    scriptPath="/s/player/later/tv.js";scriptUnavailable=true;
    assert(!console.refresh(701,quiet) && console.config.timestamp==20780001);
    scriptUnavailable=false;scriptStamp="207801234";
    assert(!console.refresh(732,quiet) && console.config.timestamp==20780001);
    pageVersion.clear();
    TvConfigCache missing;
    assert(!missing.refresh(800,quiet) && missing.config.version.empty());
    classicPage=true;
    scriptPath="/s/player/classic/tv.js";
    scriptStamp="20781";
    assert(missing.refresh(900,quiet,nullptr,&visitor));
    assert(missing.config.timestamp==20781 && missing.config.script==scriptPath && visitor=="issued=");
    configOnly=true;
    TvConfigCache backup;
    assert(backup.refresh(1000,quiet) && backup.config.timestamp==20781 && backup.config.script==scriptPath);
    // Exercise the real libcurl cookie engine across independent easy handles.
    auto attach=[](CURLSH* jar){
        CURL* easy=curl_easy_init();
        assert(easy && curl_easy_setopt(easy,CURLOPT_SHARE,jar)==CURLE_OK);
        assert(curl_easy_setopt(easy,CURLOPT_COOKIEFILE,"")==CURLE_OK);
        return easy;
    };
    CURL* first=attach(signedPlayback.handle);
    assert(curl_easy_setopt(first,CURLOPT_COOKIELIST,
        "www.youtube.com\tFALSE\t/\tTRUE\t0\tcontinuity_fixture\tok")==CURLE_OK);
    curl_easy_cleanup(first);
    for(CURLSH* jar:{signedPlayback.handle,otherPlayback.handle}){
        CURL* next=attach(jar);
        curl_slist* cookies=nullptr;
        assert(curl_easy_getinfo(next,CURLINFO_COOKIELIST,&cookies)==CURLE_OK);
        assert((cookies!=nullptr)==(jar==signedPlayback.handle));
        curl_slist_free_all(cookies);
        curl_easy_cleanup(next);
    }
    puts("PASS: TV config fetch, cooldown, offline cache, matching client version and viewer-action handling");
}
