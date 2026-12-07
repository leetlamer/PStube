#pragma once
#include <pthread.h>
#include <atomic>
#include <stdint.h>
#include <stddef.h>
#include <string.h>
namespace pstube_native {
// Exact allocation bases and verified sizes only. Unknown heap pointers must
// never be copied into the recovery pool because their readable size is unknown.
class AllocationRegistry {
    static constexpr unsigned Capacity=16384;
    struct Entry {uintptr_t pointer=0;size_t bytes=0;} entries[Capacity]{},scratch[Capacity]{};unsigned live=0,tombstones=0;
    std::atomic_flag mutex=ATOMIC_FLAG_INIT;
    void lock(){while(mutex.test_and_set(std::memory_order_acquire)){} }
    void unlock(){mutex.clear(std::memory_order_release);}
    static unsigned slot(uintptr_t p){return unsigned(((p>>5)^(p>>17))&(Capacity-1));}
    void compact(){memcpy(scratch,entries,sizeof(entries));memset(entries,0,sizeof(entries));for(const auto& e:scratch)if(e.pointer>1){unsigned at=slot(e.pointer);while(entries[at].pointer)at=(at+1)&(Capacity-1);entries[at]=e;}tombstones=0;}
public:
    static constexpr unsigned TrackedCapacity=Capacity;
    void remember(void* p,size_t n){uintptr_t key=reinterpret_cast<uintptr_t>(p);if(key<=1 || !n)return;lock();if(tombstones>Capacity/4 && live<Capacity*3/4)compact();unsigned first=Capacity;
        for(unsigned i=0;i<Capacity;++i){unsigned at=(slot(key)+i)&(Capacity-1);auto& e=entries[at];if(e.pointer==key){e.bytes=n;first=Capacity;break;}if(e.pointer==1 && first==Capacity)first=at;if(!e.pointer){if(first==Capacity)first=at;break;}}
        if(first<Capacity){if(entries[first].pointer==1)--tombstones;entries[first]={key,n};++live;}unlock();}
    size_t sizeOf(void* p){uintptr_t key=reinterpret_cast<uintptr_t>(p);if(key<=1)return 0;lock();size_t n=0;for(unsigned i=0;i<Capacity;++i){auto& e=entries[(slot(key)+i)&(Capacity-1)];if(!e.pointer)break;if(e.pointer==key){n=e.bytes;break;}}unlock();return n;}
    void forget(void* p){uintptr_t key=reinterpret_cast<uintptr_t>(p);if(key<=1)return;lock();for(unsigned i=0;i<Capacity;++i){auto& e=entries[(slot(key)+i)&(Capacity-1)];if(!e.pointer)break;if(e.pointer==key){e={1,0};--live;++tombstones;if(!live){memset(entries,0,sizeof(entries));tombstones=0;}break;}}unlock();}
};
inline AllocationRegistry allocationRegistry;
inline std::atomic<uint64_t> knownReallocRecoveries{0},unknownReallocFailures{0};
}
