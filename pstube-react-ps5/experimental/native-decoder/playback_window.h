#pragma once
#include <stdint.h>

namespace pstube_native {
// A direct VOD pass owns [first visible PTS, first visible PTS + audio budget).
// The packet at the end belongs to the next pass, including any keyframe preroll.
class PlaybackWindow {
    int64_t first=-1,span=0,resume=-1;
public:
    void configure(unsigned seconds){span=int64_t(seconds)*1000000;}
    bool boundary(int64_t pts,int64_t discardBefore){
        if(!span || pts<0 || pts<discardBefore)return false;
        if(first<0)first=pts;
        if(pts-first<span)return false;
        if(resume<0)resume=pts;
        return true;
    }
    int64_t nextPts()const{return resume;}
};
}
