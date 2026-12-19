#pragma once
#include "feature_stream.h"
#include "native_worker_attributes.h"
#include <atomic>
#include <memory>

namespace pstube_native {
inline bool fetchVideoDetails(const std::string& id,const std::string& token,Log log,
                              smarttube::PlayerFeatures& details,std::atomic<bool>* cancel=nullptr){
    auto request=smarttube::featureRequest("next","\"videoId\":"+smarttube::quoteJson(id),
                                          token.empty()?"":"Bearer "+token);
    request.userAgent=smarttube::tvUserAgent(0);
    FeatureStream parser;
    std::string unused;
    if(!ytFetch(request,unused,log,cancel,FeatureStream::WireLimit,FeatureStream::write,&parser,cancel?3:5)
       || !parser.finish())return false;
    if(cancel && (!parser.objects || parser.parseFailures || parser.oversizedObjects))return false;
    details=std::move(parser.features);
    return true;
}

// One optional details request per video. The worker cannot publish UI state,
// resolve playable URLs, or mark a video watched.
class NextVideoPreparation {
    struct Task {
        std::string id,token;
        Log log;
        smarttube::PlayerFeatures details;
        std::atomic<bool> cancelled{false};
        bool loaded=false;
        Task(const std::string& video,const std::string& access,Log trace):id(video),token(access),log(trace){}
        static void* run(void* context){
            auto& task=*static_cast<Task*>(context);
            task.loaded=fetchVideoDetails(task.id,task.token,task.log,task.details,&task.cancelled);
            return nullptr;
        }
    };
    Log log;
    std::unique_ptr<Task> job;
    std::string candidate;
    pthread_t worker{};
    bool attempted=false,running=false;
public:
    explicit NextVideoPreparation(Log trace):log(trace){}
    void plan(const std::string& id){candidate=id;attempted=false;}
    void poll(int64_t pts,int64_t end,int64_t buffered,const std::string& token){
        if(attempted || running || candidate.empty() || pts<0 || end<=pts ||
           end-pts>10000000 || end-pts<3000000 || buffered<end-500000)return;
        attempted=true;
        auto attributes=nativeWorkerAttributes.get();
        if(!attributes)return;
        job.reset(new Task(candidate,token,log));
        running=pthread_create(&worker,attributes,Task::run,job.get())==0;
        if(!running)job.reset();
        log("native_next_prepare started=%d",running);
    }
    void finish(bool automatic){
        if(!running){job.reset();return;}
        // Do not wait for a slow optional download at a transition.
        job->cancelled.store(true);
        int rc=pthread_join(worker,nullptr);
        running=false;
        if(rc){job.release();log("native_next_prepare join_rc=%d",rc);return;}
        if(!automatic || !job->loaded)job.reset();
        log("native_next_prepare ready=%d",bool(job));
    }
    bool take(const std::string& id,const std::string& token,smarttube::PlayerFeatures& details){
        if(running || !job)return false;
        auto ready=std::move(job);
        if(id!=ready->id || token!=ready->token)return false;
        details=std::move(ready->details);
        log("native_next_prepare used=1");
        return true;
    }
    ~NextVideoPreparation(){finish(false);}
};
}
