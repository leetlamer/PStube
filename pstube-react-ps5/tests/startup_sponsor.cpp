#include "../src/shared/core.h"
#include <cassert>
#include <atomic>
#include <pthread.h>
#include <thread>
#include <chrono>

namespace pstube_native {
using Log=void(*)(const char*,...);
static void quiet(const char*,...){}
static std::atomic<bool> started{false},releaseWorker{false};
static pthread_t owner;
static bool expectWorker=false;
static bool ytFetch(const smarttube::Request& request,std::string& body,Log,void*,size_t limit,void*,void*,long timeout){
    assert(request.authorization.empty() && request.httpGet);
    if(request.accept=="image/jpeg"){
        assert(request.url=="https://i.ytimg.com/preview" && limit==524288 && timeout==3);
        assert(!pthread_equal(owner,pthread_self()));
        body="fixture";
        return true;
    }
    assert(request.url.find("https://sponsor.ajay.app/api/skipSegments?")==0);
    assert(request.url.find("&videoID=abcdefghijk")!=std::string::npos);
    assert(limit==262144 && timeout==4);
    assert(bool(pthread_equal(owner,pthread_self()))!=expectWorker);
    if(!expectWorker)return false;
    started=true;
    while(!releaseWorker)std::this_thread::yield();
    body="[]";
    return true;
}
}
#include "../experimental/native-decoder/startup_sponsor_request.h"

int main(){
    using namespace pstube_native;
    owner=pthread_self();
    StartupGetRequest serial(quiet);
    serial.start("abcdefghijk",1);
    serial.finish();
    assert(!serial.ok && serial.body.empty());
    assert(nativeWorkerAttributes.prepare());
    expectWorker=true;
    StartupGetRequest parallel(quiet);
    parallel.start("abcdefghijk",1);
    const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(5);
    while(!started && std::chrono::steady_clock::now()<deadline)std::this_thread::yield();
    assert(started);
    releaseWorker=true;
    parallel.finish();
    assert(parallel.ok && parallel.body=="[]");
    puts("PASS: independent startup request, clean join, credential isolation and serial fallback");
    StartupGetRequest sheet(quiet);
    sheet.preview("https://i.ytimg.com/preview");
    sheet.finish();
    assert(sheet.ok && sheet.body=="fixture");
}
