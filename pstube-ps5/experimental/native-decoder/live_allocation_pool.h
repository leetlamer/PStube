#pragma once
#include <atomic>
#include <pthread.h>
#include <stdint.h>
#include <string.h>
namespace pstube_native {
// Bounded aligned storage for live FFmpeg allocations that the native heap rejects.
// Only exact owned bases may be freed/resized; unknown heap pointers are untouched.
class LiveAllocationPool {
    static constexpr size_t Unit=16384,Units=4096,Records=Units;
    struct Entry{size_t offset=0,size=0,units=0;} entries[Records]{};
    bool used[Units]{};uint8_t* base=nullptr;pthread_mutex_t mutex=PTHREAD_MUTEX_INITIALIZER;std::atomic<bool> active{false};
    void* allocateLocked(size_t bytes,size_t alignment){if(!bytes || bytes>Bytes || !alignment || alignment>Unit || (alignment&(alignment-1)))return nullptr;size_t units=(bytes+Unit-1)/Unit,run=0;unsigned slot=Records;for(unsigned i=0;i<Records;++i)if(!entries[i].units){slot=i;break;}if(slot==Records){++recordExhausted;return nullptr;}
        for(size_t i=0;i<Units;++i){run=used[i]?0:run+1;if(run==units){size_t start=i+1-units;for(size_t j=start;j<=i;++j)used[j]=true;entries[slot]={start*Unit,bytes,units};++live;if(live>peak)peak=live;return base+start*Unit;}}++spaceExhausted;return nullptr;}
    void releaseLocked(Entry& entry){for(size_t i=entry.offset/Unit;i<entry.offset/Unit+entry.units;++i)used[i]=false;entry={};--live;}
public:
    static constexpr size_t Bytes=Unit*Units,Minimum=1,RecordCapacity=Records;unsigned live=0,peak=0,recoveries=0,invalid=0,recordExhausted=0,spaceExhausted=0;
    bool isActive()const{return active.load();}
    bool bind(void* memory){pthread_mutex_lock(&mutex);bool ok=!base && memory && !(reinterpret_cast<uintptr_t>(memory)&(Unit-1));if(ok){base=static_cast<uint8_t*>(memory);live=peak=recoveries=invalid=recordExhausted=spaceExhausted=0;memset(used,0,sizeof(used));for(auto& entry:entries)entry={};active=true;}pthread_mutex_unlock(&mutex);return ok;}
    bool unbind(){pthread_mutex_lock(&mutex);bool ok=!live;if(ok){base=nullptr;active=false;}pthread_mutex_unlock(&mutex);return ok;}
    void* ownedNew(size_t bytes){if(!active.load() || !bytes)return nullptr;pthread_mutex_lock(&mutex);void* out=base?allocateLocked(bytes,64):nullptr;pthread_mutex_unlock(&mutex);return out;}
    void* fallback(size_t bytes,size_t alignment=64){if(!active.load() || bytes<Minimum)return nullptr;pthread_mutex_lock(&mutex);void* out=base?allocateLocked(bytes,alignment):nullptr;if(out)++recoveries;pthread_mutex_unlock(&mutex);return out;}
    bool resize(void* old,size_t bytes,void*& result){if(!old || !active.load())return false;pthread_mutex_lock(&mutex);uintptr_t begin=reinterpret_cast<uintptr_t>(base),pointer=reinterpret_cast<uintptr_t>(old);if(!base || pointer<begin || pointer-begin>=Bytes){pthread_mutex_unlock(&mutex);return false;}Entry* entry=nullptr;for(auto& item:entries)if(item.units && base+item.offset==old){entry=&item;break;}if(!entry){++invalid;result=nullptr;pthread_mutex_unlock(&mutex);return true;}result=nullptr;if(!bytes)releaseLocked(*entry);else if(bytes<=entry->units*Unit){entry->size=bytes;result=old;}else{void* next=allocateLocked(bytes,64);if(next){memcpy(next,old,entry->size);releaseLocked(*entry);result=next;}}pthread_mutex_unlock(&mutex);return true;}
    bool release(void* old){void* ignored=nullptr;return resize(old,0,ignored);}
};
inline LiveAllocationPool liveAllocationPool;
}
