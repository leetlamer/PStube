#pragma once
#include <algorithm>
#include <cstdint>
namespace pstube_native {
// After new segments arrive, allow one target duration for the next one.
inline uint64_t liveReloadIntervalMs(unsigned targetSeconds,bool advanced){
    return uint64_t(std::clamp(targetSeconds,1u,30u))*(advanced?1000u:500u);
}
inline bool keepLiveStreamForLimit(unsigned current,unsigned requested,unsigned playing,unsigned awaitingVerification){
    if(current==requested)return true;
    // The current rendition already fits a lower cap. The playlist reader can
    // still promote it within that cap without discarding the working session.
    return playing && playing<=requested && (requested<current || requested==awaitingVerification);
}
inline bool liveWindowChanged(uint64_t next,uint64_t first,bool discontinuity,uint64_t boundary){
    return next<first || (discontinuity && next<=boundary);
}
// A steady broadcast can have many timeline changes over its lifetime. Bound
// consecutive short attempts while allowing a later healthy session to recover.
struct LiveRecovery {
    unsigned shortRetries=0;
    bool retry(bool interrupted,int action,int64_t watchedUs){
        if(!interrupted || action)return false;
        if(watchedUs>=30000000)shortRetries=0;
        if(shortRetries>=2)return false;
        ++shortRetries;return true;
    }
};
}
