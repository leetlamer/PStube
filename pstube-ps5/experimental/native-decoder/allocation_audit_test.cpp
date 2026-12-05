#include <initializer_list>
#define PSTUBE_NATIVE_ALLOC_AUDIT
#define main mediaUnitMain
#include "media_test.cpp"
#undef main
static unsigned injectedFailures=0,alignedFailures=0,zeroFailures=0,legacyFailures=0,injectedMallocFailures=0,injectedCallocFailures=0;
extern "C" {
void* __real_malloc(size_t n){if(injectedMallocFailures){--injectedMallocFailures;return nullptr;}return malloc(n);}
void* __real_calloc(size_t n,size_t size){if(injectedCallocFailures){--injectedCallocFailures;return nullptr;}return calloc(n,size);}
void __real_free(void* p){free(p);}
void __real_av_free(void* p){av_free(p);}
void* __real_av_malloc(size_t n){return av_malloc(n);}
void* __real_av_mallocz(size_t n){if(zeroFailures){--zeroFailures;return nullptr;}return av_mallocz(n);}
void* __real_av_realloc(void* p,size_t n){if(injectedFailures){--injectedFailures;return nullptr;}return av_realloc(p,n);}
void* __real_av_realloc_f(void* p,size_t n,size_t s){return av_realloc_f(p,n,s);}
int __real_posix_memalign(void** p,size_t a,size_t n){if(alignedFailures){--alignedFailures;return ENOMEM;}return posix_memalign(p,a,n);}
void* __real_realloc(void* p,size_t n){if(legacyFailures){--legacyFailures;return nullptr;}return realloc(p,n);}
}
static void* arenaWorker(void*){for(unsigned i=0;i<200;++i){void* p=__wrap_av_realloc(nullptr,1000939);assert(p);memset(p,0x42,4096);assert(__wrap_realloc(p,2u*1024*1024)==p);for(unsigned j=0;j<4096;++j)assert(static_cast<uint8_t*>(p)[j]==0x42);if(i&1)__wrap_free(p);else __wrap_av_free(p);}return nullptr;}
int main(){
    {void* memory=nullptr;assert(!posix_memalign(&memory,16384,LiveAllocationPool::Bytes) && liveAllocationPool.bind(memory));
        void* legacy=nullptr;assert(!__wrap_posix_memalign(&legacy,64,4096));assert(allocationRegistry.sizeOf(legacy)==4096);memset(legacy,0x6c,4096);legacyFailures=1;void* migrated=__wrap_realloc(legacy,65536);assert(migrated && allocationRegistry.sizeOf(legacy)==0 && knownReallocRecoveries==1);for(unsigned i=0;i<4096;++i)assert(static_cast<unsigned char*>(migrated)[i]==0x6c);__wrap_free(migrated);
        for(bool zero:{false,true}){void* tracked=zero?__wrap_calloc(8,32):__wrap_malloc(256);assert(tracked && allocationRegistry.sizeOf(tracked)==256);memset(tracked,0x4a,256);legacyFailures=1;void* next=__wrap_realloc(tracked,81530);assert(next && !allocationRegistry.sizeOf(tracked));for(unsigned i=0;i<256;++i)assert(static_cast<unsigned char*>(next)[i]==0x4a);__wrap_free(next);}puts("PASS: ordinary malloc/calloc sizes tracked; rejected TLS-sized grows preserve bytes and clean up");
        void* unknown=malloc(4096);assert(unknown);memset(unknown,0x7a,4096);legacyFailures=1;assert(!__wrap_realloc(unknown,65536) && unknownReallocFailures==1);for(unsigned i=0;i<4096;++i)assert(static_cast<unsigned char*>(unknown)[i]==0x7a);free(unknown);assert(!liveAllocationPool.live && liveAllocationPool.unbind());free(memory);puts("PASS: forced legacy 64KiB grow migrates only tracked bytes; unknown allocation remains untouched");}
    {void* memory=nullptr;assert(!posix_memalign(&memory,16384,LiveAllocationPool::Bytes) && liveAllocationPool.bind(memory));injectedMallocFailures=1;void* heapRecovered=__wrap_malloc(880);assert(heapRecovered && !injectedMallocFailures);memset(heapRecovered,0x39,880);__wrap_free(heapRecovered);injectedCallocFailures=1;heapRecovered=__wrap_calloc(18,49);assert(heapRecovered && !injectedCallocFailures);for(unsigned i=0;i<18*49;++i)assert(!static_cast<unsigned char*>(heapRecovered)[i]);__wrap_free(heapRecovered);assert(!__wrap_calloc(SIZE_MAX,2) && !liveAllocationPool.live);puts("PASS: failed malloc/calloc recover in owned reserve, calloc zero-fill/overflow and matched free");for(size_t bytes:{size_t(34912),size_t(32768),size_t(86000)}){void* small=__wrap_av_mallocz(bytes);assert(small);for(size_t i=0;i<bytes;++i)assert(!static_cast<unsigned char*>(small)[i]);__wrap_av_free(small);}void* recovered=__wrap_av_mallocz(1200000);assert(recovered);for(unsigned i=0;i<1200000;++i)assert(static_cast<unsigned char*>(recovered)[i]==0);__wrap_av_free(recovered);void* grow=__wrap_av_malloc(32768);assert(grow);memset(grow,0x7b,32768);grow=__wrap_av_realloc_f(grow,65536,1);assert(grow);for(unsigned i=0;i<32768;++i)assert(static_cast<unsigned char*>(grow)[i]==0x7b);__wrap_av_free(grow);alignedFailures=1;recovered=nullptr;assert(!__wrap_posix_memalign(&recovered,64,2*1024*1024) && recovered && !(uintptr_t(recovered)&63));memset(recovered,0x5a,2*1024*1024);void* grown=__wrap_realloc(recovered,3*1024*1024);assert(grown);for(unsigned i=0;i<2*1024*1024;++i)assert(static_cast<unsigned char*>(grown)[i]==0x5a);__wrap_free(grown);assert(liveAllocationPool.recoveries==3 && !liveAllocationPool.live && !liveAllocationPool.invalid && liveAllocationPool.unbind());free(memory);puts("PASS: rejected codec-private allocation and aligned planes recover with zero fill, matched grow/free and no live allocations");}
    for(auto& c:allocationCounters){c.calls=0;c.failures=0;c.largestFailure=0;c.lastError=0;}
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
