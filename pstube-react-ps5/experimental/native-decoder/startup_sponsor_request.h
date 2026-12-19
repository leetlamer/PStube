#pragma once
#include "native_worker_attributes.h"
#include "../../src/content_services.h"
namespace pstube_native {
// Only the playback owner parses or publishes optional startup responses.
class StartupGetRequest {
    smarttube::Request request;
    Log log;
    pthread_t thread{};
    bool running=false;
    size_t limit=262144;
    long timeout=4;
    static void* load(void* context){
        auto& job=*static_cast<StartupGetRequest*>(context);
        job.ok=ytFetch(job.request,job.body,job.log,nullptr,job.limit,nullptr,nullptr,job.timeout);
        return nullptr;
    }
    void launch(const char* label){
        auto attributes=nativeWorkerAttributes.get();
        running=attributes && pthread_create(&thread,attributes,load,this)==0;
        log(label,running);
        if(!running)load(this);
    }
public:
    std::string body;
    bool ok=false;
    explicit StartupGetRequest(Log trace):log(trace){}
    StartupGetRequest(const StartupGetRequest&)=delete;
    void start(const std::string& id,unsigned categories){
        request.httpGet=true;
        request.url="https://sponsor.ajay.app/api/skipSegments?categories="+probe::sponsorQuery(categories)+
                    "&actionTypes=%5B%22skip%22%5D&videoID="+id;
        request.userAgent="PStube PS5";
        launch("native_startup_sponsor parallel=%d");
    }
    void preview(const std::string& url){
        request.httpGet=true;
        request.url=url;
        request.userAgent="PStube PS5";
        request.accept="image/jpeg";
        limit=524288;
        timeout=3;
        launch("native_startup_preview parallel=%d");
    }
    void finish(){if(running){pthread_join(thread,nullptr);running=false;}}
    ~StartupGetRequest(){finish();}
};
}
