#include "../src/shared/core.h"
#include <atomic>
#include <cassert>
#include <cstdio>
#include <curl/curl.h>
namespace pstube_native {
using Log=void(*)(const char*,...);
static int requests=0;
static bool offline=false;
static std::string pageValue="issued_by_page%3D";
static std::string scriptPath="/s/player/test/tv.js";
static CURLSH* expectedPageSession=nullptr;
static void quiet(const char*,...) {}
static bool ytFetch(const smarttube::Request& req,std::string&,Log,std::atomic<bool>*,
                    size_t,size_t (*write)(char*,size_t,size_t,void*),void* parser,long,CURLSH* session=nullptr){
    ++requests;
    assert(req.authorization.empty() && req.httpGet);
    assert(session==(req.url=="https://www.youtube.com/tv"?expectedPageSession:nullptr));
    if(offline)return false;
    std::string body;
    if(req.url=="https://www.youtube.com/tv")
        body=R"({"INNERTUBE_CLIENT_VERSION":"7.20261206","jsUrl":")"+scriptPath+R"(","VISITOR_DATA":")"+pageValue+"\"}";
    else {
        assert(req.url=="https://www.youtube.com"+scriptPath);
        body="var config={signatureTimestamp:20780};";
    }
    for(char c:body)assert(write(&c,1,1,parser)==1);
    return true;
}
}
#include "../experimental/native-decoder/tv_config_fetch.h"
int main(){
    using namespace pstube_native;
    TvConfigCache cache;
    assert(cache.refresh(0,quiet) && requests==2);
    assert(!cache.refresh(20,quiet) && requests==2);
    auto request=smarttube::anonymousPlayerRequest("abcdefghijk",0,"issued",cache.config.version,cache.config.timestamp);
    smarttube::Json json;std::string error;
    assert(smarttube::parseJson(request.body,json,error));
    const auto* context=json.get("context")->get("client");
    assert(context->string("clientVersion")==request.clientVersion && request.clientVersion=="7.20261206");
    assert(context->string("visitorData")==request.visitorData);
    assert(json.get("playbackContext")->get("contentPlaybackContext")->integer("signatureTimestamp")==20780);
    auto other=smarttube::anonymousPlayerRequest("abcdefghijk",1,"",cache.config.version,cache.config.timestamp);
    assert(other.body.find("20780")==std::string::npos && other.clientVersion!=request.clientVersion);
    assert(requiresViewerAction("LOGIN_REQUIRED") && requiresViewerAction("CONTENT_CHECK_REQUIRED") && !requiresViewerAction("OK"));
    auto live=smarttube::anonymousPlayerRequest("abcdefghijk",1,"",{},0,{3840,2160});
    assert(smarttube::parseJson(live.body,json,error));
    context=json.get("context")->get("client");
    assert(context->integer("screenHeightPoints")==2160 && context->integer("screenWidthPoints")==3840);
    assert(json.get("playbackContext")->get("devicePlaybackCapabilities")->get("supportsVp9Encoding")->text=="true");
    assert(other.body.find("screenHeightPoints")==std::string::npos && other.body.find("devicePlaybackCapabilities")==std::string::npos);
    auto invalid=smarttube::anonymousPlayerRequest("abcdefghijk",1,"",{},0,{99999,2160});
    assert(invalid.body==other.body);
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
    auto resumed=smarttube::anonymousPlayerRequest("abcdefghijk",0,visitor,cache.config.version,cache.config.timestamp);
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
