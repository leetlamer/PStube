#pragma once
#include <algorithm>
#include <cstdint>

namespace pstube_native {
// One measurement per fully validated range. Pack both fields into one atomic
// publication so the render thread never reads the producer's mutable counters.
inline uint64_t deliverySample(uint64_t sequence,uint64_t bytes,uint64_t elapsedUs){
    if(!elapsedUs || bytes<256*1024 || bytes>16*1024*1024)return 0;
    return (sequence<<32) | std::min<uint64_t>(UINT32_MAX,bytes*8000000/elapsedUs);
}
inline uint64_t averageVideoRate(uint64_t bytes,int64_t durationUs){
    if(durationUs<=0 || bytes>UINT64_MAX/8000000)return 0;
    return bytes*8000000/uint64_t(durationUs);
}

struct DeliveryTrend {
    uint64_t lastSample=0,sum=0;
    unsigned slow=0;
    int64_t firstReserve=0;
    uint64_t observe(uint64_t sample,uint64_t demand,int64_t reserve,int64_t played,
                     int64_t remaining,bool repeatedWait){
        if(!sample || !demand || played<6000000 || remaining<15000000)return 0;
        if(sample!=lastSample){
            lastSample=sample;
            uint64_t rate=uint32_t(sample);
            if(!rate || rate*10>=demand*9){
                slow=0;sum=0;
                return 0;
            }
            if(!slow)firstReserve=reserve;
            if(slow<3){sum+=rate;++slow;}
            else sum=sum-sum/3+rate;
        }
        if(slow<3 || reserve>8000000 || (!repeatedWait && firstReserve-reserve<1500000))return 0;
        return sum/slow;
    }
};

// Keep the original format list for manual selection. Only the current video
// has a temporary Automatic limit. Never switch between HDR and SDR here.
struct VodAdaptation {
    unsigned selected=0,pending=0;
    uint64_t switchedAt=0;
    void reset(){*this={};}
    bool ready(uint64_t now)const{return !switchedAt || now-switchedAt>=45000000;}
    template<class Source,class Expired>
    bool propose(const Source& source,uint64_t rate,int64_t durationUs,Expired expired){
        if(!rate || source.hdr10 || source.height<=360)return false;
        const auto budget=rate*8/10;
        const auto demand=averageVideoRate(source.videoBytes,durationUs);
        unsigned best=0,bestHeight=0,bestFps=0,lowest=0;
        uint64_t lowestRate=UINT64_MAX;
        for(const auto& track:source.fileTracks){
            const auto& f=track.format;
            if(track.hdr || !f.id || !f.height || f.height>=unsigned(source.height) ||
               track.url.empty() || expired(track.url))continue;
            const auto cost=averageVideoRate(track.bytes,durationUs);
            if(!cost || cost>=demand)continue;
            if(cost<lowestRate){lowestRate=cost;lowest=f.id;}
            if(cost<=budget && (f.height>bestHeight || (f.height==bestHeight && f.milliFps>bestFps))){
                best=f.id;bestHeight=f.height;bestFps=f.milliFps;
            }
        }
        pending=best?best:lowest;
        return pending!=0;
    }
};
}
