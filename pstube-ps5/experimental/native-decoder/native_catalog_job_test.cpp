#define PSTUBE_CATALOG_JOB_HOST
#include "../../src/shared/core.h"
#include <atomic>
#include <curl/curl.h>
#include <pthread.h>
#include <cassert>
#include <cstdio>
#include <unistd.h>
namespace pstube_native {
using Log=void(*)(const char*,...);void quiet(const char*,...){};static unsigned requests=0;static bool emptyFeed=false;
bool ytFetch(const smarttube::Request& request,std::string& body,Log,std::atomic<bool>* cancel,size_t limit,curl_write_callback writer=nullptr,void* context=nullptr,long=25){assert(!cancel->load());++requests;std::string wire;
 if(request.url.find("/next")!=std::string::npos){assert(request.body.find("abcdefghijk")!=std::string::npos);wire=R"({"videoOwnerRenderer":{"title":{"simpleText":"ABC example"},"navigationEndpoint":{"browseEndpoint":{"browseId":"UCcanonical"}}}})";}
 else if(request.body.find("EgdzdHJlYW1z")!=std::string::npos){assert(request.clientNumber=="1" && request.authorization.empty() && request.body.find("WEB")!=std::string::npos && request.body.find("UCcanonical")!=std::string::npos);wire=R"({"videoRenderer":{"videoId":"12345678901","title":{"simpleText":"24/7 broadcast"},"badges":[{"metadataBadgeRenderer":{"style":"BADGE_STYLE_TYPE_LIVE_NOW","label":"LIVE"}}]}})";}
 else if(request.body.find("UCcanonical")!=std::string::npos)wire="{}";
 else if(emptyFeed)wire="{}";else wire=R"({"videoRenderer":{"videoId":"abcdefghijk","title":{"simpleText":"Uploaded video"}}})";
 assert(wire.size()<limit);if(writer){for(char& c:wire)assert(writer(&c,1,1,context)==1);}else body=wire;return true;}
}
#include "native_catalog.h"
int main(){using namespace pstube_native;auto request=smarttube::featureRequest("browse",R"("browseId":"FEsubscriptions","params":"opaque-channel-filter")","Bearer fixture");NativeCatalogJob job(quiet,request,false,0,"FEsubscriptions");assert(job.start());for(unsigned i=0;i<2000 && !job.done.load();++i)usleep(1000);assert(job.done.load() && job.success && job.videos.size()==2 && job.videos[0].id=="12345678901" && job.videos[0].badge=="LIVE" && job.videos[1].id=="abcdefghijk" && requests==4);job.finish();emptyFeed=true;requests=0;NativeCatalogJob empty(quiet,request,false,0,"FEsubscriptions");assert(empty.start());for(unsigned i=0;i<2000 && !empty.done.load();++i)usleep(1000);assert(empty.done.load() && !empty.success && empty.videos.empty() && requests==1);empty.finish();puts("PASS: subscription feed canonical identity, missing homepage live card, WEB Live-tab request and live-first merge");}
