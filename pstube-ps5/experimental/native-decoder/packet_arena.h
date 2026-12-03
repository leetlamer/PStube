#pragma once
#include "decoder_session.h"
#include <atomic>
namespace pstube_native {
// Diagnostic allocator bridge. Only owns exact slot bases; never copies unknown heap blocks.
class PacketArena {
    pthread_mutex_t mutex=PTHREAD_MUTEX_INITIALIZER;
    std::atomic<bool> enabled{false};uint8_t* base=nullptr;size_t sizes[8]{};
public:
    static constexpr size_t Slot=8u*1024*1024,Bytes=8*Slot,Minimum=256u*1024;
    unsigned allocations=0,resizes=0,releases=0,exhausted=0,invalid=0,live=0,peak=0;
    bool bind(void* memory){pthread_mutex_lock(&mutex);bool ok=!base && memory;if(ok){base=static_cast<uint8_t*>(memory);memset(sizes,0,sizeof(sizes));allocations=resizes=releases=exhausted=invalid=live=peak=0;enabled.store(true,std::memory_order_release);}pthread_mutex_unlock(&mutex);return ok;}
    bool unbind(){pthread_mutex_lock(&mutex);bool ok=!live;if(ok){base=nullptr;enabled.store(false,std::memory_order_release);}pthread_mutex_unlock(&mutex);return ok;}
    bool reallocate(void* old,size_t bytes,void*& result){if(!enabled.load(std::memory_order_acquire))return false;pthread_mutex_lock(&mutex);bool handled=false;result=nullptr;
        uintptr_t start=reinterpret_cast<uintptr_t>(base),ptr=reinterpret_cast<uintptr_t>(old);
        if(base && old && ptr>=start && ptr-start<Bytes){handled=true;size_t delta=ptr-start;unsigned slot=static_cast<unsigned>(delta/Slot);
            if(delta%Slot || !sizes[slot])++invalid;
            else if(!bytes){sizes[slot]=0;--live;++releases;}
            else if(bytes<=Slot){sizes[slot]=bytes;result=old;++resizes;}
            else ++exhausted;
        }else if(base && !old && bytes>=Minimum && bytes<=Slot){handled=true;for(unsigned i=0;i<8;++i)if(!sizes[i]){sizes[i]=bytes;result=base+i*Slot;++allocations;++live;if(live>peak)peak=live;break;}if(!result)++exhausted;}
        pthread_mutex_unlock(&mutex);return handled;
    }
    bool release(void* ptr){if(!ptr)return false;void* ignored=nullptr;return reallocate(ptr,0,ignored);}
};
inline PacketArena packetArena;
class NativePacketArena {
    DecoderApi& api;Log log;DirectBlock memory;bool bound=false;
public:
    NativePacketArena(DecoderApi& functions,Log logger):api(functions),log(logger){}
    bool open(){memory.size=PacketArena::Bytes;int rc=api.allocateDirect(0,api.directLimit(),memory.size,0x4000,12,&memory.offset);if(rc){memory.offset=-1;return false;}rc=api.mapDirect(&memory.address,memory.size,0x33,0,memory.offset,0x4000);bound=!rc && memory.address && packetArena.bind(memory.address);bool ok=bound;log("packet_arena_open ok=%d bytes=%zu slots=8 slot_bytes=%zu minimum=%zu",ok,memory.size,PacketArena::Slot,PacketArena::Minimum);return ok;}
    bool close(){if(!memory.address && memory.offset<0)return true;
        log("packet_arena_result allocations=%u resizes=%u releases=%u live=%u peak=%u exhausted=%u invalid=%u",packetArena.allocations,packetArena.resizes,packetArena.releases,packetArena.live,packetArena.peak,packetArena.exhausted,packetArena.invalid);
        bool clean=!bound || (!packetArena.invalid && !packetArena.exhausted);if(bound && !packetArena.unbind()){log("packet_arena_retained live_ownership=1");return false;}bound=false;bool ok=true;if(memory.address){ok=api.unmap(memory.address,memory.size)==0;memory.address=nullptr;}if(memory.offset>=0){ok=api.releaseDirect(memory.offset,memory.size)==0 && ok;memory.offset=-1;}return ok && clean;
    }
    ~NativePacketArena(){close();}
};
}
