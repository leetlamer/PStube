#pragma once
#include "tile.h"
#include <pthread.h>

// The display thread owns submissions. Workers operate on disjoint row ranges
// and release the source and destination before the display thread submits a flip.
class ParallelTiler {
    struct Worker {
        ParallelTiler* owner=nullptr;
        pthread_t thread{};
        unsigned first=0,last=0;
        bool pending=false;
    } workers_[2];
    pthread_mutex_t mutex_=PTHREAD_MUTEX_INITIALIZER;
    pthread_cond_t changed_=PTHREAD_COND_INITIALIZER;
    unsigned available_=0,inFlight_=0,width_=0,columns_=0;
    bool stop_=false;
    const uint32_t* source_=nullptr;
    uint32_t* destination_=nullptr;

    static void* entry(void* arg){
        auto& worker=*static_cast<Worker*>(arg);
        auto& self=*worker.owner;
        pthread_mutex_lock(&self.mutex_);
        for(;;){
            while(!worker.pending && !self.stop_)pthread_cond_wait(&self.changed_,&self.mutex_);
            if(self.stop_)break;
            worker.pending=false;
            pthread_mutex_unlock(&self.mutex_);
            tileFrameRows(self.source_,self.destination_,self.width_,worker.first,worker.last,self.columns_);
            pthread_mutex_lock(&self.mutex_);
            if(!--self.inFlight_)pthread_cond_broadcast(&self.changed_);
        }
        pthread_mutex_unlock(&self.mutex_);
        return nullptr;
    }
public:
    ParallelTiler()=default;
    ParallelTiler(const ParallelTiler&)=delete;
    ParallelTiler& operator=(const ParallelTiler&)=delete;
    ~ParallelTiler(){close();pthread_cond_destroy(&changed_);pthread_mutex_destroy(&mutex_);}
    bool start(size_t stackBytes=2*1024*1024,unsigned count=1){
        if(available_)return true;
        pthread_attr_t attr;
        if(pthread_attr_init(&attr))return false;
        if(!pthread_attr_setstacksize(&attr,stackBytes)){
            stop_=false;
            while(available_<2 && available_<count){
                auto& worker=workers_[available_];worker.owner=this;
                if(pthread_create(&worker.thread,&attr,entry,&worker))break;
                ++available_;
            }
        }
        pthread_attr_destroy(&attr);
        return available_!=0;
    }
    unsigned workerCount()const{return available_;}
    void rows(const uint32_t* source,uint32_t* destination,unsigned width,unsigned first,unsigned last,unsigned columns=0){
        if(last<=first)return;
        const unsigned count=width>=2560?available_:(available_?1u:0u);
        unsigned step=((last-first)/(count+1))&~3u;
        if(!count || step<4){tileFrameRows(source,destination,width,first,last,columns);return;}
        pthread_mutex_lock(&mutex_);
        width_=width;columns_=columns;source_=source;destination_=destination;inFlight_=count;
        for(unsigned i=0;i<count;++i){
            auto& worker=workers_[i];
            worker.first=first+(i+1)*step;
            worker.last=i+1==count?last:worker.first+step;
            worker.pending=true;
        }
        pthread_cond_broadcast(&changed_);pthread_mutex_unlock(&mutex_);
        tileFrameRows(source,destination,width,first,first+step,columns);
        pthread_mutex_lock(&mutex_);
        while(inFlight_)pthread_cond_wait(&changed_,&mutex_);
        pthread_mutex_unlock(&mutex_);
    }
    void frame(const uint32_t* source,uint32_t* destination,unsigned width,unsigned height){rows(source,destination,width,0,height);}
    void close(){
        if(!available_)return;
        pthread_mutex_lock(&mutex_);stop_=true;pthread_cond_broadcast(&changed_);pthread_mutex_unlock(&mutex_);
        for(unsigned i=0;i<available_;++i)pthread_join(workers_[i].thread,nullptr);
        available_=0;
    }
};
