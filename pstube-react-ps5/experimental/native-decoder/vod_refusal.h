#pragma once
#include <stdint.h>

namespace pstube_native {
enum class VideoDenial { None, Forbidden, CanRefresh, BeforePlayback, SegmentStart, SegmentPlaying, Verification };

// Read both readers after joining the workers. A buffered producer can exit
// successfully even though the server refused its next request.
struct VodRefusal {
    bool video=false,audio=false;
    bool any()const{return video || audio;}

    bool safeAfterWorkers(bool packetsOk,bool playbackOk,bool decoderClosedForRefresh,
                          bool audioClosed,int audioReadError,bool released)const{
        if(!any() || !decoderClosedForRefresh || !audioClosed || audioReadError || !released)return false;
        // A packet failure needs a matching video refusal. If packets were
        // still queued when playback broke, require a confirmed audio refusal.
        return packetsOk ? (playbackOk || audio) : video;
    }

    VideoDenial classify(bool segmented,bool stopped,bool closed,bool displayed,int64_t lastPts)const{
        if(!any())return VideoDenial::None;
        if(stopped || !closed || displayed!=(lastPts>=0))return VideoDenial::Forbidden;
        if(segmented)return displayed?VideoDenial::SegmentPlaying:VideoDenial::SegmentStart;
        return displayed?VideoDenial::CanRefresh:VideoDenial::BeforePlayback;
    }
};
}
