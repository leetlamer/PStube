#pragma once
#include <stdint.h>
namespace pstube_native {
// The display thread owns the controller and the last rendered frame.
// Service its normal controls outside media locks, including during stalls.
struct PlaybackWait {
    int (*poll)(void*)=nullptr;
    void* context=nullptr;
    int action=0;
    unsigned polls=0;
    uint64_t longestUs=0;

    bool service(uint64_t (*clock)(),uint64_t& next,uint64_t& deadline){
        if(!poll)return true;
        uint64_t now=clock();
        if(now<next)return true;
        ++polls;
        action=poll(context);
        uint64_t after=clock();
        uint64_t spent=after>=now?after-now:0;
        if(spent>longestUs)longestUs=spent;
        // Time in the user's pause or seek dialog is not a network timeout.
        deadline+=spent;
        next=after+16000;
        return action==0;
    }
};
}
