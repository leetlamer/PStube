#pragma once
#include <atomic>
#include <algorithm>
#include <pthread.h>
#include <stdint.h>
#include <string.h>
namespace pstube_native {
// Bounded aligned storage for live FFmpeg allocations that the native heap rejects.
// Only exact owned bases may be freed/resized; unknown heap pointers are untouched.
class LiveAllocationPool {
    static constexpr size_t Unit=16384,MaxUnits=16384,Records=4096;
    struct Entry{size_t offset=0,size=0,units=0;} entries[Records]{};
    size_t boundUnits=0;bool used[MaxUnits]{};uint8_t* base=nullptr;pthread_mutex_t mutex=PTHREAD_MUTEX_INITIALIZER;std::atomic<bool> active{false};
    void* allocateLocked(size_t bytes,size_t alignment){if(!bytes || bytes>boundUnits*Unit || !alignment || alignment>Unit || (alignment&(alignment-1)))return nullptr;size_t units=(bytes+Unit-1)/Unit,run=0;unsigned slot=Records;for(unsigned i=0;i<Records;++i)if(!entries[i].units){slot=i;break;}if(slot==Records){++recordExhausted;return nullptr;}
        for(size_t i=0;i<boundUnits;++i){run=used[i]?0:run+1;if(run==units){size_t start=i+1-units;for(size_t j=start;j<=i;++j)used[j]=true;entries[slot]={start*Unit,bytes,units};++live;if(live>peak)peak=live;return base+start*Unit;}}++spaceExhausted;return nullptr;}
    void releaseLocked(Entry& entry){for(size_t i=entry.offset/Unit;i<entry.offset/Unit+entry.units;++i)used[i]=false;entry={};--live;}
public:
    static constexpr size_t Bytes=64u*1024*1024,MaxBytes=MaxUnits*Unit,Minimum=1,RecordCapacity=Records;unsigned live=0,peak=0,recoveries=0,invalid=0,recordExhausted=0,spaceExhausted=0;
    bool isActive()const{return active.load();}
    size_t capacity()const{return boundUnits*Unit;}
    bool bind(void* memory,size_t bytes=Bytes){pthread_mutex_lock(&mutex);bool ok=!base && bytes>=Unit && bytes<=MaxBytes && bytes%Unit==0 && memory && !(reinterpret_cast<uintptr_t>(memory)&(Unit-1));if(ok){boundUnits=bytes/Unit;base=static_cast<uint8_t*>(memory);live=peak=recoveries=invalid=recordExhausted=spaceExhausted=0;memset(used,0,sizeof(used));for(auto& entry:entries)entry={};active=true;}pthread_mutex_unlock(&mutex);return ok;}
    bool unbind(){pthread_mutex_lock(&mutex);bool ok=!live;if(ok){base=nullptr;boundUnits=0;active=false;}pthread_mutex_unlock(&mutex);return ok;}
    void* ownedNew(size_t bytes){if(!active.load() || !bytes)return nullptr;pthread_mutex_lock(&mutex);void* out=base?allocateLocked(bytes,64):nullptr;pthread_mutex_unlock(&mutex);return out;}
    void* fallback(size_t bytes,size_t alignment=64){if(!active.load() || bytes<Minimum)return nullptr;pthread_mutex_lock(&mutex);void* out=base?allocateLocked(bytes,alignment):nullptr;if(out)++recoveries;pthread_mutex_unlock(&mutex);return out;}
    bool resize(void* old,size_t bytes,void*& result){if(!old || !active.load())return false;pthread_mutex_lock(&mutex);uintptr_t begin=reinterpret_cast<uintptr_t>(base),pointer=reinterpret_cast<uintptr_t>(old);if(!base || pointer<begin || pointer-begin>=boundUnits*Unit){pthread_mutex_unlock(&mutex);return false;}Entry* entry=nullptr;for(auto& item:entries)if(item.units && base+item.offset==old){entry=&item;break;}if(!entry){++invalid;result=nullptr;pthread_mutex_unlock(&mutex);return true;}result=nullptr;if(!bytes)releaseLocked(*entry);else if(bytes<=entry->units*Unit){entry->size=bytes;result=old;}else if(bytes<=boundUnits*Unit){
            const size_t start=entry->offset/Unit,needed=(bytes+Unit-1)/Unit;
            const size_t end=start+entry->units;
            if(needed<=boundUnits-start && std::find(used+end,used+start+needed,true)==used+start+needed){
                std::fill(used+end,used+start+needed,true);
                entry->units=needed;entry->size=bytes;result=old;
            }else{
                void* next=allocateLocked(bytes,64);
                if(next){memcpy(next,old,entry->size);releaseLocked(*entry);result=next;}
            }
        }pthread_mutex_unlock(&mutex);return true;}
    bool release(void* old){void* ignored=nullptr;return resize(old,0,ignored);}
};
inline LiveAllocationPool liveAllocationPool;
}
