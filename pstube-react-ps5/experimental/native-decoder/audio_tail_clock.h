#pragma once
#include <stdint.h>
namespace pstube_native {
// The direct playback window reserves two nominal video frames. At
// fractional frame rates the final timestamp can be further ahead still.
constexpr uint64_t DirectTailUs=100000;
inline bool directAudioTail(int64_t pts,int64_t end){
    return end>0 && pts>=0 && pts<=end && uint64_t(end-pts)<=DirectTailUs;
}
// Normally the clock covers just the submitted 1024-sample block. At a
// confirmed clean drain, let the last picture follow real elapsed time
// for at most another 100 ms. Never advance through a stall or cancellation.
inline uint64_t audioClockElapsed(uint64_t elapsed,bool finalPicture,bool drained){
    const uint64_t limit=21333+(finalPicture && drained?DirectTailUs:0);
    return elapsed<limit?elapsed:limit;
}

// Rounding the final 1024-sample block separately can lose a microsecond.
// Preserve interpolation within the block and the existing clean-tail cap.
inline uint64_t audioPositionUs(uint64_t frames,uint64_t elapsed){
    if(frames<1024)return 0;
    if(elapsed>=21333)return frames*1000000/48000+(elapsed-21333);
    return (frames-1024)*1000000/48000+elapsed;
}

// A seek into an all-black fade can render every requested frame without
// ever producing a bright pixel. Require a verified short, complete ending.
inline bool completedBlackOutro(int64_t seek,int64_t first,int64_t last,int64_t end,
                                uint64_t shown,unsigned target,bool cleanEof){
    return cleanEof && seek>0 && first>=seek && last>=first && end>=last &&
           end-seek<=500000 && end-last<=250000 && target>=6 && shown==target;
}

// Discard only already-decoded, stale pictures. Keep showing progress even
// when the decoder cannot keep up. Never skip into a future timestamp.
struct VideoCatchUp {
    uint64_t skipped=0,maxLagUs=0;
    unsigned consecutive=0;
    bool active=false;
    bool late(bool healthy,uint64_t audioUs,int64_t origin,int64_t previous,int64_t current){
        if(!healthy || origin<0 || previous<origin || current<=previous){
            active=false;consecutive=0;return false;
        }
        const uint64_t position=uint64_t(current-origin);
        const uint64_t lag=audioUs>position?audioUs-position:0;
        if(lag>maxLagUs)maxLagUs=lag;
        active=active?lag>40000:lag>=250000;
        if(!active)consecutive=0;
        return active;
    }
    bool discard(int64_t origin,int64_t current,int64_t next,uint64_t audioUs){
        if(!active || consecutive>=6 || next<=current || uint64_t(next-origin)>audioUs){
            consecutive=0;return false;
        }
        ++skipped;++consecutive;return true;
    }
};
}
