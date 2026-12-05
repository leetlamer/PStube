#include "../../src/shared/core.h"
#include <atomic>
#include <curl/curl.h>
#include <pthread.h>
#include <cerrno>
#include <cassert>
#include <cstdio>
#include <vector>
namespace pstube_native{using Log=void(*)(const char*,...);std::vector<std::string> urls;unsigned configRequests=0;bool reelOnly=false;bool failRecord=false,missingAccount=false;void quiet(const char*,...){}
bool ytFetch(const smarttube::Request& request,std::string&,Log,std::atomic<bool>*,size_t,curl_write_callback writer,void* context,long,CURLSH* session=nullptr){if(request.url=="https://www.youtube.com/tv" || request.url=="https://www.youtube.com/s/player/revision/tv.js"){
    assert(request.httpGet && request.authorization.empty() && !session);++configRequests;
    std::string data=request.url.back()=='v'?R"({"INNERTUBE_CLIENT_VERSION":"7.20261201","jsUrl":"/s/player/revision/tv.js"})":R"(x={signatureTimestamp:20780})";
    for(char c:data)assert(writer(&c,1,1,context)==1);return true;
}assert(session);assert(request.authorization=="Bearer fixture-token");urls.push_back(request.url);if(request.url.find("/browse")!=std::string::npos){std::string catalog=R"({"videoRenderer":{"videoId":"abcdefghijk","title":{"simpleText":"Fixture"}}})";assert(writer && writer(catalog.data(),1,catalog.size(),context)==catalog.size());return true;}if(!request.httpGet){assert(request.body.find("\"cpn\":")!=std::string::npos && request.visitorData.empty());smarttube::Json requestJson;std::string err;assert(smarttube::parseJson(request.body,requestJson,err));bool nested=request.url.find("/reel/")!=std::string::npos;
assert(requestJson.get("playbackContext"));if(nested)assert(requestJson.get("playerRequest"));assert(request.body.find("\"signatureTimestamp\":20780")!=std::string::npos);
if(missingAccount || (reelOnly && !nested)){char denial[]="{\"playabilityStatus\":{\"status\":\"UNPLAYABLE\"}}";return writer(denial,1,sizeof(denial)-1,context)==sizeof(denial)-1;}std::string fixture=R"({"playbackTracking":{"videostatsPlaybackUrl":{"baseUrl":"https://www.youtube.com/api/stats/playback?ei=other&vm=wrong&of=wrong"},"videostatsWatchtimeUrl":{"baseUrl":"https://s.youtube.com/api/stats/watchtime?ei=fallback&vm=fixture%2Btoken&of=origin&muted=1"}}})";if(nested)fixture="{\"playerResponse\":{\"videoDetails\":{\"videoId\":\"abcdefghijk\"},"+fixture.substr(1)+"}";
assert(writer && writer(fixture.data(),1,fixture.size(),context)==fixture.size());}return !request.httpGet || !failRecord;}}

#include "native_watch_history.h"
int main(){
    using namespace pstube_native;assert(nativeWorkerAttributes.prepare());NativeWatchHistory history(quiet);
    std::string record="https://www.youtube.com/api/stats/playback?ei=x",watch="https://www.youtube.com/api/stats/watchtime?ei=x";
    assert(!history.start(record,watch,"",10000000,5000000));
    assert(!history.start(record,watch,"fixture-token",10000000,1000000));
    auto run=[&](bool complete=false){urls.clear();assert(history.start(record,watch,"fixture-token",12345678,5000000,"abcdefghijk",60000000,7345678,"",complete));history.finish();};
    run();assert(urls.size()==5 && urls[1].find("/browse")!=std::string::npos && urls[4].find("/browse")!=std::string::npos);
    for(unsigned i:{2u,3u}){assert(urls[i].find("ei=fallback")!=std::string::npos && urls[i].find("vm=fixture%2Btoken")!=std::string::npos);
        assert(urls[i].find("muted=")==std::string::npos && urls[i].find("len=60.000")!=std::string::npos);}
    auto nonce=historyQueryValue(urls[2],"cpn");assert(nonce.size()==16 && nonce==historyQueryValue(urls[3],"cpn"));
    assert(historyQueryValue(urls[2],"cmt")=="7.345" && historyQueryValue(urls[3],"st")=="7.345" && historyQueryValue(urls[3],"et")=="12.345");
    run(true);assert(historyQueryValue(urls[2],"cpn")!=nonce && historyQueryValue(urls[2],"final")=="1" && historyQueryValue(urls[3],"et")=="60.000");
    failRecord=true;run();assert(urls.size()==3);failRecord=false;
    missingAccount=true;run();assert(urls.size()==3 && std::none_of(urls.begin(),urls.end(),[](const auto& u){return u.find("/stats/")!=std::string::npos;}));
    missingAccount=false;reelOnly=true;run();assert(urls.size()==7 && urls[2].find("/reel/")!=std::string::npos);
    assert(configRequests==2 && !nativeHistoryUrl("https://s.youtube.com.evil.invalid/api/stats/watchtime?","watchtime"));
    puts("PASS: canonical account-bound events, unique session nonce, completion and partial progress, prior and subsequent account history checks, rejection and fallback");
}
