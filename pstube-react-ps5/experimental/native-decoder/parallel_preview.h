#pragma once
#include "nv12_preview.h"
#include "native_hdr10.h"
#include <pthread.h>
namespace pstube_native {
class ParallelPreview {
    pthread_mutex_t mutex=PTHREAD_MUTEX_INITIALIZER;pthread_cond_t changed=PTHREAD_COND_INITIALIZER;
    pthread_t thread{};bool started=false,stop=false,pending=false,done=true,result=false;
    struct Job {const uint8_t* source=nullptr;size_t bytes=0;unsigned width=0,height=0,pitch=0;uint32_t* output=nullptr;size_t words=0;unsigned ow=0,oh=0,split=0;bool filtered=false,hdr=false;} job;
    static bool rows(const Job& j,unsigned begin,unsigned end){if(j.hdr)return renderNative10Bit(j.source,j.bytes,j.width,j.height,j.pitch,j.output,j.ow,j.oh,begin,end);return (j.filtered?previewNv12Filtered:previewNv12)(j.source,j.bytes,j.width,j.height,j.pitch,j.output,j.words,j.ow,j.oh,begin,end);}
    static void* entry(void* context){static_cast<ParallelPreview*>(context)->work();return nullptr;}
    void work(){pthread_mutex_lock(&mutex);for(;;){while(!pending && !stop)pthread_cond_wait(&changed,&mutex);if(stop)break;
        Job current=job;pending=false;pthread_mutex_unlock(&mutex);bool ok=rows(current,current.split,current.oh);
        pthread_mutex_lock(&mutex);result=ok;done=true;pthread_cond_broadcast(&changed);}pthread_mutex_unlock(&mutex);}
public:
    ParallelPreview()=default;ParallelPreview(const ParallelPreview&)=delete;ParallelPreview& operator=(const ParallelPreview&)=delete;
    ~ParallelPreview(){close();pthread_cond_destroy(&changed);pthread_mutex_destroy(&mutex);}
    bool start(){if(started)return true;stop=false;pending=false;done=true;pthread_attr_t attr;int rc=pthread_attr_init(&attr);if(rc)return false;
        rc=pthread_attr_setstacksize(&attr,256*1024);if(!rc)rc=pthread_create(&thread,&attr,entry,this);pthread_attr_destroy(&attr);started=rc==0;return started;}
    bool frame(const uint8_t* source,size_t bytes,unsigned width,unsigned height,unsigned pitch,uint32_t* output,size_t words,unsigned ow,unsigned oh,bool filtered=false,bool hdr=false){
        if(uint64_t(ow)*oh>words)return false;
        Job current{source,bytes,width,height,pitch,output,words,ow,oh,oh/2,filtered,hdr};
        if(!started || oh<2)return rows(current,0,oh);
        pthread_mutex_lock(&mutex);job=current;done=false;pending=true;pthread_cond_broadcast(&changed);pthread_mutex_unlock(&mutex);
        bool ok=rows(current,0,current.split);pthread_mutex_lock(&mutex);while(!done)pthread_cond_wait(&changed,&mutex);ok=ok && result;pthread_mutex_unlock(&mutex);return ok;}
    void close(){if(!started)return;pthread_mutex_lock(&mutex);stop=true;pthread_cond_broadcast(&changed);pthread_mutex_unlock(&mutex);pthread_join(thread,nullptr);started=false;}
};
}
