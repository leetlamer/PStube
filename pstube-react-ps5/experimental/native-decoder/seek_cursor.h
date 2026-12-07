#pragma once
#include "seek_bounds.h"
#include "native_service_state.h"
namespace pstube_native {
inline int64_t NativeSeekDestination=-1;
inline bool NativeFastSeek=false;
inline unsigned NativeQualityDestination=0;
inline bool nativeSeekIdleReady(uint64_t now,uint64_t lastInput,uint32_t buttons){return !buttons && now>=lastInput && now-lastInput>=1200000;}
struct SeekCursor {
    int64_t position=0,duration=0;
    explicit SeekCursor(int64_t start,int64_t length):position(boundedSeek(start,length)),duration(length){if(duration<=0)position=std::min<int64_t>(position,43200000000ll);}
    void move(bool forward,bool fast,bool accelerated=false){int64_t delta=(fast?(accelerated?60000000:30000000):10000000);int64_t limit=duration>0?std::max<int64_t>(0,duration-500000):43200000000ll;position=forward?(delta>=limit-position?limit:position+delta):(position<=delta?0:position-delta);}
};
}
