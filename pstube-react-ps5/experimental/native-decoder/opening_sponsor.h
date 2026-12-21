#pragma once
#include "native_service_state.h"
#include "startup_sponsor_request.h"

namespace pstube_native {
// Scoped to one playback attempt. Start after resolution, then use media open
// time for the transfer. Only the playback owner can publish skip decisions.
class OpeningSponsor {
    StartupGetRequest request;
    Log log;
    std::string video;
    unsigned categories=0;
public:
    explicit OpeningSponsor(Log trace):request(trace),log(trace){}
    void begin(const std::string& id){
        if(categories || id.empty() || !NativeSponsorEnabled || !NativeSponsorCategories || NativeSponsorFetched)return;
        video=id;
        categories=NativeSponsorCategories;
        request.start(video,categories);
    }
    void publish(int64_t durationUs,uint64_t (*clockUs)()){
        if(!categories)return;
        const auto before=clockUs();
        request.finish();
        const auto wait=clockUs()-before;
        const unsigned mask=categories;
        categories=0;
        if(video!=NativeServiceVideoId || !NativeSponsorEnabled || NativeSponsorCategories!=mask)return;
        NativeSponsorFetched=true;
        smarttube::Json json;
        std::string error;
        if(request.ok && smarttube::parseJson(request.body,json,error)){
            const double duration=double(durationUs)/1000000;
            NativeSponsorSegments=probe::sponsorSkips(json,mask,NativeSponsorMinimum,duration);
            NativeSponsorMarkers=probe::sponsorSkips(json,mask,NativeSponsorMinimum,duration,false);
        }
        std::string().swap(request.body);
        log("native_sponsorblock loaded=%zu enabled=1 remaining_wait_us=%llu",
            NativeSponsorSegments.size(),(unsigned long long)wait);
    }
};
}
