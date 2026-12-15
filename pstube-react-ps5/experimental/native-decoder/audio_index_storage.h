#pragma once
#include "live_allocation_pool.h"
#include <atomic>
#include <pthread.h>

namespace pstube_native {
// FFmpeg appends index and timing entries at each MP4 fragment. Start these
// arrays in tracked memory, before a native realloc can lose the ability to
// grow an untracked heap block. The existing realloc/free hooks own the rest.
struct AudioIndexStats {
    unsigned pooled=0,missed=0,failures=0;
    size_t largest=0;
};

class AudioIndexScope {
    static inline std::atomic<pthread_t> owner{};
    // Accessed only by the thread holding the scope.
    static inline AudioIndexStats* stats=nullptr;
    bool acquired=false;
public:
    explicit AudioIndexScope(AudioIndexStats* current){
        if(!current)return;
        pthread_t empty{};
        acquired=owner.compare_exchange_strong(empty,pthread_self());
        if(acquired)stats=current;
    }
    AudioIndexScope(const AudioIndexScope&)=delete;
    AudioIndexScope& operator=(const AudioIndexScope&)=delete;
    ~AudioIndexScope(){
        if(acquired){stats=nullptr;owner.store(pthread_t{});}
    }
    static AudioIndexStats* currentThread(){
        auto thread=owner.load();
        return thread && thread==pthread_self()?stats:nullptr;
    }
};

using FastRealloc=void*(*)(void*,unsigned*,size_t);
inline void* resizeAudioIndex(void* old,unsigned* capacity,size_t minimum,FastRealloc original){
    auto* stats=AudioIndexScope::currentThread();
    if(!stats || minimum<=*capacity)return original(old,capacity,minimum);
    stats->largest=std::max(stats->largest,minimum);
    if(!old && !*capacity && minimum<=8u*1024*1024){
        if(void* memory=liveAllocationPool.ownedNew(minimum)){
            *capacity=static_cast<unsigned>(minimum);
            ++stats->pooled;
            return memory;
        }
        ++stats->missed;
    }
    // FFmpeg keeps its own bounds, growth formula and failure semantics.
    void* result=original(old,capacity,minimum);
    if(!result)++stats->failures;
    return result;
}
}

#ifdef PSTUBE_NATIVE_ALLOC_AUDIT
extern "C" void* __real_av_fast_realloc(void*,unsigned*,size_t);
extern "C" void* __wrap_av_fast_realloc(void* old,unsigned* capacity,size_t minimum){
    return pstube_native::resizeAudioIndex(old,capacity,minimum,__real_av_fast_realloc);
}
#endif
