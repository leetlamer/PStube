#pragma once
#include "smarttube_resolver.h"
#include "native_worker_attributes.h"

namespace pstube_native {
// Only resolve the replacement here. The playback owner joins this worker
// before considering a switch and enforces the normal teardown/identity gates.
class DirectRefresh {
    struct Job {
        RefreshContext context;
        ReloadSource reload;
        std::string video,playlist;
        Log log=nullptr;
        unsigned ceiling=0;
        bool resolved=false;
        YouTubeSelection selection;
    };
    std::unique_ptr<Job> job;
    pthread_t thread{};
    bool running=false,attempted=false;
    static void* entry(void* opaque){
        auto& task=*static_cast<Job*>(opaque);
        task.resolved=resolveYouTube(task.selection,task.log,task.video.c_str(),task.ceiling,
                                     task.playlist,&task.context,&task.reload);
        return nullptr;
    }
public:
    void start(const YouTubeSelection& current,unsigned ceiling,const std::string& playlist,Log logger){
        if(attempted)return;
        attempted=true;
        const auto* attr=nativeWorkerAttributes.get();
        if(!attr)return;
        job.reset(new(std::nothrow) Job);
        if(!job)return;
        auto& issuing=current.accountMedia?job->context.account:job->context.guest;
        issuing.cache.nextRefresh=0;
        job->reload={current.issuer,false,current.accountMedia};
        job->video=current.metadata.id;
        job->playlist=playlist;
        job->ceiling=ceiling;
        job->log=logger;
        int rc=pthread_create(&thread,attr,entry,job.get());
        running=rc==0;
        if(!running)job.reset();
        logger("vod_background_refresh started=%d rc=%d",running,rc);
    }
    bool finish(bool cancel){
        if(!running)return true;
        if(cancel)job->context.cancelled.store(true);
        if(pthread_join(thread,nullptr)!=0)return false;
        running=false;
        if(cancel)job.reset();
        return true;
    }
    bool available()const{return job && !running;}
    bool take(YouTubeSelection& result){
        if(!available())return false;
        attempted=false;
        auto task=std::move(job);
        if(task->context.token!=NativeAccessToken)return false;
        if(!task->resolved){
            NativePlaybackError=std::move(task->context.error);
            return false;
        }
        result=std::move(task->selection);
        return true;
    }
    ~DirectRefresh(){
        // Keep worker-owned storage alive even on a platform join error.
        if(!finish(true))job.release();
    }
};
}
