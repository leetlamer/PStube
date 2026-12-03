#define PSTUBE_NATIVE_ALLOC_AUDIT
#define main mediaUnitMain
#include "media_test.cpp"
#undef main
static unsigned injectedFailures=0;
extern "C" {
void __real_free(void* p){free(p);}
void __real_av_free(void* p){av_free(p);}
void* __real_av_malloc(size_t n){return av_malloc(n);}
void* __real_av_mallocz(size_t n){return av_mallocz(n);}
void* __real_av_realloc(void* p,size_t n){if(injectedFailures){--injectedFailures;return nullptr;}return av_realloc(p,n);}
void* __real_av_realloc_f(void* p,size_t n,size_t s){return av_realloc_f(p,n,s);}
int __real_posix_memalign(void** p,size_t a,size_t n){return posix_memalign(p,a,n);}
void* __real_realloc(void* p,size_t n){return realloc(p,n);}
}
static void* arenaWorker(void*){for(unsigned i=0;i<200;++i){void* p=__wrap_av_realloc(nullptr,1000939);assert(p);memset(p,0x42,4096);assert(__wrap_realloc(p,2u*1024*1024)==p);for(unsigned j=0;j<4096;++j)assert(static_cast<uint8_t*>(p)[j]==0x42);if(i&1)__wrap_free(p);else __wrap_av_free(p);}return nullptr;}
int main(){
    assert(runMemorySanity(log));
    void* p=__wrap_av_malloc(4096);assert(p);av_free(p);
    assert(!__wrap_av_malloc(SIZE_MAX));
    assert(allocationCounters[0].calls==2 && allocationCounters[0].failures==1);
    p=__wrap_av_mallocz(4096);assert(p);for(unsigned i=0;i<4096;++i)assert(static_cast<unsigned char*>(p)[i]==0);av_free(p);
    p=__wrap_av_realloc(nullptr,4096);assert(p);av_free(p);
    assert(!__wrap_av_realloc_f(nullptr,SIZE_MAX,2));assert(allocationCounters[3].failures==1);
    p=nullptr;assert(__wrap_posix_memalign(&p,64,4096)==0);assert(!(reinterpret_cast<uintptr_t>(p)&63));free(p);
    p=__wrap_realloc(nullptr,4096);assert(p);free(p);
    setAllocationRetry(true);
    p=av_realloc(nullptr,65536);assert(p);memset(p,0x5a,65536);injectedFailures=1;
    void* resized=__wrap_av_realloc(p,169405);assert(resized && injectedFailures==0);
    for(unsigned i=0;i<65536;++i)assert(static_cast<unsigned char*>(resized)[i]==0x5a);
    assert(reallocRecoveries==1 && reallocRetryCalls==1);av_free(resized);
    p=av_realloc(nullptr,65536);assert(p);memset(p,0xa5,65536);injectedFailures=4;
    assert(!__wrap_av_realloc(p,169405) && injectedFailures==0);
    for(unsigned i=0;i<65536;++i)assert(static_cast<unsigned char*>(p)[i]==0xa5);
    assert(reallocExhausted==1 && reallocRetryCalls==4);av_free(p);
    injectedFailures=4;assert(!__wrap_av_realloc(nullptr,9u*1024*1024));assert(injectedFailures==3);injectedFailures=0;
    setAllocationRetry(false);setNullAllocationFallback(true);injectedFailures=1;
    p=__wrap_av_realloc(nullptr,169405);assert(p && nullFallbackAttempts==1 && nullFallbackRecovered==1);memset(p,0x3c,169405);
    resized=__wrap_av_realloc(p,200000);assert(resized);for(unsigned i=0;i<169405;++i)assert(static_cast<unsigned char*>(resized)[i]==0x3c);av_free(resized);
    p=av_realloc(nullptr,4096);assert(p);injectedFailures=1;assert(!__wrap_av_realloc(p,169405));assert(nullFallbackAttempts==1);av_free(p);
    injectedFailures=1;assert(!__wrap_av_realloc(nullptr,9u*1024*1024));assert(nullFallbackAttempts==1);injectedFailures=0;
    setNullAllocationFallback(false);reportAllocationAudit(log,"host_direct_wrapper_test");
    void* arenaMemory=nullptr;assert(posix_memalign(&arenaMemory,0x4000,PacketArena::Bytes)==0 && packetArena.bind(arenaMemory));
    injectedFailures=1;p=__wrap_av_realloc(nullptr,1000939);assert(p && injectedFailures==1 && packetArena.live==1);memset(p,0x3c,1000939);assert(__wrap_realloc(p,5u*1024*1024)==p);for(unsigned i=0;i<1000939;++i)assert(static_cast<uint8_t*>(p)[i]==0x3c);assert(!__wrap_av_realloc(p,PacketArena::Slot+1));assert(!packetArena.unbind());__wrap_av_free(p);assert(packetArena.live==0);injectedFailures=0;
    void* slots[8]{};for(auto& item:slots){item=__wrap_av_realloc(nullptr,PacketArena::Minimum);assert(item);}assert(!__wrap_realloc(nullptr,PacketArena::Minimum));for(auto item:slots)__wrap_free(item);assert(packetArena.live==0);
    p=__wrap_av_realloc_f(nullptr,512,1024);assert(p && packetArena.live==1);assert(!__wrap_av_realloc_f(p,SIZE_MAX,2) && packetArena.live==0);
    p=__wrap_realloc(nullptr,PacketArena::Minimum);assert(p && !__wrap_av_realloc_f(p,PacketArena::Slot+1,1) && packetArena.live==0);
    p=__wrap_realloc(nullptr,PacketArena::Minimum);assert(p && !__wrap_av_realloc(p,0) && packetArena.live==0);
    pthread_t workers[4]{};for(auto& worker:workers)assert(pthread_create(&worker,nullptr,arenaWorker,nullptr)==0);for(auto worker:workers)assert(pthread_join(worker,nullptr)==0);assert(packetArena.live==0 && packetArena.invalid==0);
    assert(packetArena.unbind());free(arenaMemory);assert(packetArena.live==0 && packetArena.invalid==0);
    {DecoderApi a{};a.directLimit=limit;a.allocateDirect=alloc;a.mapDirect=map;a.releaseDirect=release;a.unmap=unmap;NativePacketArena scope(a,log);assert(scope.open());void* owned=__wrap_av_realloc(nullptr,1000939);assert(owned && !scope.close());__wrap_free(owned);assert(scope.close() && active==0);}
    puts("PASS: arena concurrent ownership and retained-live close/retry");
    puts("PASS: arena allocation/resize/data/ownership/free/overflow/exhaustion checks");
    puts("PASS: heap/mutex sanity and direct wrapper accounting; host does not interpose libraries");
}
