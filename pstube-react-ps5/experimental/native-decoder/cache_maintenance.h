#pragma once
#include "../../src/shared/app_storage.h"
#include <atomic>
#include <cstdint>
#include <string>

namespace pstube_native {
enum class CacheKind { Images, Metadata };
constexpr unsigned imageSlots=128,metadataSlots=256;
constexpr size_t metadataLimit=16384;
inline std::string cacheSlotPath(CacheKind kind,unsigned slot,const std::string& base=PSTUBE_CACHE){
    if(kind==CacheKind::Images)return base+"/icon-"+std::to_string(slot%imageSlots)+".jpgcache";
    return base+"/metadata-"+std::to_string(slot%metadataSlots)+".json";
}
// Count malformed reads separately from expired entries and slot collisions.
// Report only aggregate sizes and counts, never video IDs or URLs.
struct CacheReadStats {
    std::atomic<unsigned> invalid{0},largest{0},hits{0},openErrors{0};
    void record(size_t size){
        ++hits;
        unsigned prior=largest.load();
        while(prior<size && !largest.compare_exchange_weak(prior,unsigned(size))){}
    }
};
inline CacheReadStats imageReads,metadataReads;

struct CleanupResult {
    unsigned removed=0,failed=0,missing=0;
    int firstError=0;
    const char* stage="none";
    void fail(const char* operation,int error){
        if(!failed){stage=operation;firstError=error;}
        ++failed;
    }
    bool cancelled=false;
    uint64_t bytes=0;
};
// Only the fixed slots and their abandoned staging files belong to this cache.
// The caller has already joined the thumbnail and metadata workers.
template<class Progress>
CleanupResult clearCacheSlots(CacheKind kind,Progress progress){
    CleanupResult result;
    if(!appStorage::directory(PSTUBE_ROOT,false) || !appStorage::directory(PSTUBE_CACHE,true)){
        result.fail("directory",errno);
        return result;
    }
    const unsigned slots=kind==CacheKind::Images?imageSlots:metadataSlots;
    for(unsigned i=0;i<slots;++i){
        if(!progress(i,slots)){result.cancelled=true;break;}
        const auto slot=cacheSlotPath(kind,i);
        for(const auto& path:{slot,slot+".tmp"}){
            struct stat info{};
            int fd=appStorage::openRegular(path.c_str(),info);
            if(fd<0){
                if(errno==ENOENT)++result.missing;
                else result.fail("open_or_stat",errno);
                continue;
            }
            if(close(fd)!=0){result.fail("close",errno);continue;}
            if(!appStorage::allowed(path.c_str())){result.fail("path",errno);continue;}
            if(unlink(path.c_str())!=0){
                if(errno==ENOENT)++result.missing;
                else result.fail("unlink",errno);
                continue;
            }
            ++result.removed;
            if(info.st_size>0)result.bytes+=uint64_t(info.st_size);
        }
    }
    return result;
}
}
