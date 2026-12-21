#pragma once
#include "seek_bounds.h"
#include "native_service_state.h"
namespace pstube_native {
inline int64_t NativeSeekDestination=-1;
inline bool NativeFastSeek=false;
inline unsigned NativeQualityDestination=0;
// Fetch a missing visible sheet sooner. Keep speculative requests conservative.
inline bool previewDue(uint64_t now,uint64_t since,bool cached){
    return now>=since && now-since>=(cached?150000u:60000u);
}
struct SeekDelay {
    static constexpr uint64_t DelayUs=3000000;
    uint64_t lastInput;
    bool held;
    explicit SeekDelay(uint64_t now,bool down):lastInput(now),held(down){}
    unsigned update(uint64_t now,bool down){
        // Start on the first poll after release, even if a preview took time to draw.
        if(down || held || now<lastInput)lastInput=now;
        held=down;
        const uint64_t elapsed=now-lastInput;
        if(elapsed>=DelayUs)return 0;
        return unsigned((DelayUs-elapsed+999999)/1000000);
    }
};
struct SeekCursor {
    int64_t position=0,duration=0;
    explicit SeekCursor(int64_t start,int64_t length):position(boundedSeek(start,length)),duration(length){if(duration<=0)position=std::min<int64_t>(position,43200000000ll);}
    void move(bool forward,bool fast){
        const int64_t delta=fast?30000000:10000000;
        const int64_t limit=duration>0?std::max<int64_t>(0,duration-500000):43200000000ll;
        position=forward?(delta>=limit-position?limit:position+delta):(position<=delta?0:position-delta);
    }
};
}
