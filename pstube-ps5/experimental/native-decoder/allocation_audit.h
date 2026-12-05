#pragma once
#include <atomic>
#include "packet_arena.h"
#include "allocation_registry.h"
#include "live_allocation_pool.h"
#include <errno.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
extern "C" {
#include <libavutil/mem.h>
}
namespace pstube_native {
#ifdef PSTUBE_NATIVE_ALLOC_AUDIT
struct AllocationCounter {
    std::atomic<uint64_t> calls{0},failures{0},largestFailure{0};
    std::atomic<int> lastError{0};
};
inline AllocationCounter allocationCounters[6];
inline std::atomic<uint64_t> heapMallocFailures{0},heapCallocFailures{0},heapFallbackRecoveries{0};
inline std::atomic<bool> allocationRetryEnabled{false},nullAllocationFallbackEnabled{false};
inline std::atomic<uint64_t> nullFallbackAttempts{0},nullFallbackRecovered{0},nullFallbackFailed{0};
inline void setNullAllocationFallback(bool enabled){nullAllocationFallbackEnabled=enabled;}
inline std::atomic<uint64_t> reallocInitialFailures{0},reallocRetryCalls{0},reallocRecoveries{0},reallocExhausted{0};
inline std::atomic<bool> lastFailedReallocWasNull{false};
inline void setAllocationRetry(bool enabled){allocationRetryEnabled=enabled;}

inline void recordAllocation(unsigned kind,size_t bytes,bool failed,int error){
    auto& counter=allocationCounters[kind];++counter.calls;
    if(!failed || !bytes)return;
    ++counter.failures;counter.lastError=error;
    uint64_t previous=counter.largestFailure.load();
    while(previous<bytes && !counter.largestFailure.compare_exchange_weak(previous,bytes)){}
}
inline void reportAllocationAudit(Log log,const char* label){
    log("known_realloc_recovery label=%s recovered=%llu unknown_failures=%llu tracking_capacity=%u",label,(unsigned long long)knownReallocRecoveries.load(),(unsigned long long)unknownReallocFailures.load(),AllocationRegistry::TrackedCapacity);
    log("heap_fallback label=%s malloc_failures=%llu calloc_failures=%llu recovered=%llu",label,(unsigned long long)heapMallocFailures.load(),(unsigned long long)heapCallocFailures.load(),(unsigned long long)heapFallbackRecoveries.load());
    log("null_realloc_fallback label=%s enabled=%d attempts=%llu recovered=%llu failed=%llu",label,nullAllocationFallbackEnabled.load(),(unsigned long long)nullFallbackAttempts.load(),(unsigned long long)nullFallbackRecovered.load(),(unsigned long long)nullFallbackFailed.load());
    log("realloc_retry_audit label=%s enabled=%d initial_failures=%llu retry_calls=%llu recovered=%llu exhausted=%llu last_failed_old_null=%d",label,allocationRetryEnabled.load(),(unsigned long long)reallocInitialFailures.load(),(unsigned long long)reallocRetryCalls.load(),(unsigned long long)reallocRecoveries.load(),(unsigned long long)reallocExhausted.load(),lastFailedReallocWasNull.load());
    const char* names[]={"av_malloc","av_mallocz","av_realloc","av_realloc_f","posix_memalign","realloc"};
    for(unsigned i=0;i<6;++i){auto& c=allocationCounters[i];
        log("allocation_audit label=%s scope=process_cumulative function=%s calls=%llu failures=%llu largest_failed_bytes=%llu last_error=%d",label,names[i],(unsigned long long)c.calls.load(),(unsigned long long)c.failures.load(),(unsigned long long)c.largestFailure.load(),c.lastError.load());}
}
#else
inline void reportAllocationAudit(Log,const char*){}
#endif
inline bool memoryFamilyProbe(Log log,bool ffmpeg){
    size_t original=65536,grown=1048576,shrunk=4096;
    auto* memory=static_cast<uint8_t*>(ffmpeg?av_realloc(nullptr,original):malloc(original));
    if(!memory){log("heap_probe family=%s stage=allocate ok=0",ffmpeg?"av_realloc":"stdlib");return false;}
    for(size_t i=0;i<original;++i)memory[i]=static_cast<uint8_t>(i*17+11);
    auto* larger=static_cast<uint8_t*>(ffmpeg?av_realloc(memory,grown):realloc(memory,grown));
    if(!larger){if(ffmpeg)av_free(memory);else free(memory);log("heap_probe family=%s stage=grow ok=0",ffmpeg?"av_realloc":"stdlib");return false;}
    bool ok=true;for(size_t i=0;i<original;++i)if(larger[i]!=static_cast<uint8_t>(i*17+11)){ok=false;break;}
    for(size_t i=original;i<grown;++i)larger[i]=static_cast<uint8_t>(i*17+11);
    auto* smaller=static_cast<uint8_t*>(ffmpeg?av_realloc(larger,shrunk):realloc(larger,shrunk));
    if(!smaller){if(ffmpeg)av_free(larger);else free(larger);log("heap_probe family=%s stage=shrink ok=0",ffmpeg?"av_realloc":"stdlib");return false;}
    for(size_t i=0;i<shrunk;++i)if(smaller[i]!=static_cast<uint8_t>(i*17+11)){ok=false;break;}
    if(ffmpeg)av_free(smaller);else free(smaller);
    log("heap_probe family=%s grow_shrink_preserves_bytes=%d",ffmpeg?"av_realloc":"stdlib",ok);return ok;
}
struct MutexAuditTask {
    pthread_mutex_t* mutex;std::atomic<unsigned>* inside;std::atomic<unsigned>* overlap;std::atomic<int>* error;
    static void* entry(void* context){auto& task=*static_cast<MutexAuditTask*>(context);
        for(unsigned i=0;i<64;++i){int rc=pthread_mutex_lock(task.mutex);if(rc){*task.error=rc;return nullptr;}
            if(task.inside->fetch_add(1))++*task.overlap;
            sceKernelUsleep(100);task.inside->fetch_sub(1);rc=pthread_mutex_unlock(task.mutex);if(rc){*task.error=rc;return nullptr;}}
        return nullptr;
    }
};
inline bool mutexAudit(Log log,bool explicitInit){
    pthread_mutex_t mutex=PTHREAD_MUTEX_INITIALIZER;int init=explicitInit?pthread_mutex_init(&mutex,nullptr):0;
    if(init){log("mutex_audit explicit=%d init_rc=%d ok=0",explicitInit,init);return false;}
    std::atomic<unsigned> inside{0},overlap{0};std::atomic<int> error{0};MutexAuditTask task{&mutex,&inside,&overlap,&error};pthread_t threads[2]{};
    unsigned created=0;int create=0,joined=0;pthread_attr_t attr;int attrRc=pthread_attr_init(&attr);
    if(!attrRc){attrRc=pthread_attr_setstacksize(&attr,2*1024*1024);if(!attrRc)for(;created<2;++created){create=pthread_create(&threads[created],&attr,MutexAuditTask::entry,&task);if(create)break;}pthread_attr_destroy(&attr);}
    for(unsigned i=0;i<created;++i){int rc=pthread_join(threads[i],nullptr);if(rc)joined=rc;}
    int destroy=pthread_mutex_destroy(&mutex);bool ok=!attrRc && !create && created==2 && !joined && !error.load() && !overlap.load() && !destroy;
    log("mutex_audit explicit=%d attr_rc=%d create_rc=%d threads=%u join_rc=%d lock_unlock_error=%d overlap=%u destroy_rc=%d ok=%d",explicitInit,attrRc,create,created,joined,error.load(),overlap.load(),destroy,ok);return ok;
}
inline bool runMemorySanity(Log log){
    bool standard=memoryFamilyProbe(log,false),ffmpeg=memoryFamilyProbe(log,true);
    void* aligned=nullptr;int rc=posix_memalign(&aligned,64,65536);bool alignment=rc==0 && aligned && !(reinterpret_cast<uintptr_t>(aligned)&63);
    if(aligned)free(aligned);auto* av=av_malloc(65536);bool avOk=av!=nullptr;if(av)av_free(av);
    log("heap_probe aligned_rc=%d aligned_ok=%d av_malloc_ok=%d",rc,alignment,avOk);
    bool lazy=mutexAudit(log,false),explicitMutex=mutexAudit(log,true);reportAllocationAudit(log,"preflight");
    bool ok=standard && ffmpeg && alignment && avOk && lazy && explicitMutex;log("memory_sync_preflight ok=%d",ok);return ok;
}
}
#ifdef PSTUBE_NATIVE_ALLOC_AUDIT
extern "C" {
void __real_free(void*);void __real_av_free(void*);
void* __real_malloc(size_t);void* __real_calloc(size_t,size_t);
void* __wrap_malloc(size_t n){void* p=__real_malloc(n);if(p)pstube_native::allocationRegistry.remember(p,n);if(!p && n){++pstube_native::heapMallocFailures;p=pstube_native::liveAllocationPool.fallback(n);if(p)++pstube_native::heapFallbackRecoveries;}return p;}
void* __wrap_calloc(size_t count,size_t size){if(size && count>SIZE_MAX/size){errno=ENOMEM;return nullptr;}void* p=__real_calloc(count,size);size_t bytes=count*size;if(p)pstube_native::allocationRegistry.remember(p,bytes);if(!p && bytes){++pstube_native::heapCallocFailures;p=pstube_native::liveAllocationPool.fallback(bytes);if(p){memset(p,0,bytes);++pstube_native::heapFallbackRecoveries;}}return p;}

void __wrap_free(void* p){pstube_native::allocationRegistry.forget(p);if(!pstube_native::liveAllocationPool.release(p) && !pstube_native::packetArena.release(p))__real_free(p);}
void __wrap_av_free(void* p){pstube_native::allocationRegistry.forget(p);if(!pstube_native::liveAllocationPool.release(p) && !pstube_native::packetArena.release(p))__real_av_free(p);}
void* __real_av_malloc(size_t);void* __real_av_mallocz(size_t);void* __real_av_realloc(void*,size_t);void* __real_av_realloc_f(void*,size_t,size_t);
int __real_posix_memalign(void**,size_t,size_t);void* __real_realloc(void*,size_t);
void* __wrap_av_malloc(size_t n){void* p=n>=32768?pstube_native::liveAllocationPool.ownedNew(n):nullptr;if(p)return p;p=__real_av_malloc(n);if(p)pstube_native::allocationRegistry.remember(p,n);pstube_native::recordAllocation(0,n,!p,errno);if(!p)p=pstube_native::liveAllocationPool.fallback(n);return p;}
void* __wrap_av_mallocz(size_t n){void* p=n>=32768?pstube_native::liveAllocationPool.ownedNew(n):nullptr;if(p){memset(p,0,n);return p;}p=__real_av_mallocz(n);if(p)pstube_native::allocationRegistry.remember(p,n);pstube_native::recordAllocation(1,n,!p,errno);if(!p){p=pstube_native::liveAllocationPool.fallback(n);if(p)memset(p,0,n);}return p;}
void* __wrap_av_realloc(void* old,size_t n){
    void* arena=nullptr;if(pstube_native::liveAllocationPool.resize(old,n,arena))return arena;if(pstube_native::packetArena.reallocate(old,n,arena))return arena;
    void* owned=!old?pstube_native::liveAllocationPool.ownedNew(n):nullptr;if(owned)return owned;
    void* p=__real_av_realloc(old,n);pstube_native::recordAllocation(2,n,!p,errno);
    if(p || !n)return p;
    if(!old){p=pstube_native::liveAllocationPool.fallback(n);if(p)return p;}
    ++pstube_native::reallocInitialFailures;pstube_native::lastFailedReallocWasNull=old==nullptr;
    if(!old && n<=8u*1024*1024 && pstube_native::nullAllocationFallbackEnabled){
        ++pstube_native::nullFallbackAttempts;p=malloc(n);
        if(p)++pstube_native::nullFallbackRecovered;else ++pstube_native::nullFallbackFailed;
        return p;
    }
    if(!pstube_native::allocationRetryEnabled || n>8u*1024*1024)return p;
    const unsigned delays[]={1000,4000,16000};
    for(unsigned delay:delays){sceKernelUsleep(delay);++pstube_native::reallocRetryCalls;
        p=__real_av_realloc(old,n);pstube_native::recordAllocation(2,n,!p,errno);
        if(p){++pstube_native::reallocRecoveries;return p;}}
    ++pstube_native::reallocExhausted;return nullptr;
}
void* __wrap_av_realloc_f(void* old,size_t n,size_t width){bool overflow=width && n>SIZE_MAX/width;size_t bytes=overflow?SIZE_MAX:n*width;void* arena=nullptr;
    if(overflow && (pstube_native::liveAllocationPool.release(old) || pstube_native::packetArena.release(old))){pstube_native::recordAllocation(3,bytes,true,ENOMEM);return nullptr;}
    if(!overflow && pstube_native::liveAllocationPool.resize(old,bytes,arena)){if(!arena && bytes && old)pstube_native::liveAllocationPool.release(old);return arena;}
    if(!overflow && pstube_native::packetArena.reallocate(old,bytes,arena)){if(!arena && bytes && old)pstube_native::packetArena.release(old);pstube_native::recordAllocation(3,bytes,!arena,arena?0:ENOMEM);return arena;}
    void* owned=!overflow && !old?pstube_native::liveAllocationPool.ownedNew(bytes):nullptr;if(owned)return owned;
    void* p=__real_av_realloc_f(old,n,width);pstube_native::recordAllocation(3,bytes,!p,errno);return p;}
int __wrap_posix_memalign(void** out,size_t alignment,size_t n){int rc=__real_posix_memalign(out,alignment,n);if(!rc && out)pstube_native::allocationRegistry.remember(*out,n);pstube_native::recordAllocation(4,n,rc!=0,rc);if(rc && out && alignment>=sizeof(void*) && !(alignment&(alignment-1))){void* recovered=pstube_native::liveAllocationPool.fallback(n,alignment);if(recovered){*out=recovered;return 0;}}return rc;}
void* __wrap_realloc(void* old,size_t n){void* arena=nullptr;if(pstube_native::liveAllocationPool.resize(old,n,arena))return arena;if(pstube_native::packetArena.reallocate(old,n,arena))return arena;size_t known=pstube_native::allocationRegistry.sizeOf(old);void* p=__real_realloc(old,n);pstube_native::recordAllocation(5,n,!p,errno);
    if(p || !n){pstube_native::allocationRegistry.forget(old);if(p && n)pstube_native::allocationRegistry.remember(p,n);return p;}
    if(!old || known){p=pstube_native::liveAllocationPool.fallback(n);if(p && old){memcpy(p,old,known<n?known:n);pstube_native::allocationRegistry.forget(old);__real_free(old);++pstube_native::knownReallocRecoveries;}}
    else ++pstube_native::unknownReallocFailures;return p;}
}
#endif
