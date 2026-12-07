#define PSTUBE_CATALOG_JOB_HOST
#include "../src/shared/core.h"
#include <atomic>
#include <cassert>
#include <curl/curl.h>
#include <unistd.h>

namespace pstube_native {
using Log=void(*)(const char*,...);
static void quiet(const char*,...){}
static bool unavailable=false;
static const std::string channel="UCabcdefghijklmnopqrstuv";

bool ytFetch(const smarttube::Request& request,std::string&,Log,std::atomic<bool>*,size_t,
             curl_write_callback writer,void* context,long=25){
    std::string wire;
    if(request.body.find("VLUUabcdefghijklmnopqrstuv")!=std::string::npos){
        assert(request.authorization=="Bearer fixture");
        if(unavailable)return false;
        wire=R"({"contents":[{"playlistVideoRenderer":{"videoId":"recent00001","title":{"simpleText":"Recent"}}},{"playlistVideoRenderer":{"videoId":"older000002","title":{"simpleText":"Older"}}},{"nextContinuationData":{"continuation":"older-page"}}]})";
    }else if(request.body.find("videos-tab")!=std::string::npos){
        assert(unavailable);
        wire=R"({"videoRenderer":{"videoId":"fallback001","title":{"simpleText":"Latest video"}}})";
    }else{
        assert(request.body.find(channel)!=std::string::npos);
        wire=R"({"videoRenderer":{"videoId":"live0000001","title":{"simpleText":"On air"},"badges":[{"metadataBadgeRenderer":{"label":"LIVE","style":"BADGE_STYLE_TYPE_LIVE_NOW"}}]}})";
    }
    return writer(wire.data(),1,wire.size(),context)==wire.size();
}
}
#include "../experimental/native-decoder/native_catalog.h"
int main(){
    using namespace pstube_native;
    auto tab=smarttube::featureRequest("browse","\"browseId\":"+smarttube::quoteJson(channel)+",\"params\":\"videos-tab\"","Bearer fixture");
    for(bool fallback:{false,true}){
        unavailable=fallback;
        NativeCatalogJob job(quiet,tab,false,0,channel);
        assert(job.start());
        while(!job.done.load())usleep(1000);
        job.finish();
        assert(job.success && job.videos.at(0).id=="live0000001");
        if(fallback){
            assert(job.videos.size()==2 && job.videos[1].id=="fallback001" && job.executed.body==tab.body);
        }else{
            assert(job.videos.size()==3 && job.videos[1].id=="recent00001" && job.videos[2].id=="older000002");
            assert(job.executed.body.find("VLUUabcdefghijklmnopqrstuv")!=std::string::npos && job.continuation=="older-page");
        }
    }
}
