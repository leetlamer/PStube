#pragma once
#include "../../src/ps5_abi.h"
#include <algorithm>

namespace pstube_native {
inline bool closeSponsorPage(uint32_t pressed){
    return (pressed&(PS5_PAD_BUTTON_CIRCLE|PS5_PAD_BUTTON_CROSS|PS5_PAD_BUTTON_OPTIONS))!=0;
}

class ExitPrompt {
    static constexpr uint64_t WindowUs=1500000;
    uint64_t firstBack=0;
    bool armed=false,visible=false,yes=false;
public:
    enum class Result { Pass, Opened, Handled, Cancelled, Confirmed };
    bool open()const{return visible;}
    bool yesSelected()const{return yes;}

    // Use button edges so holding Back cannot count as the second press.
    Result update(uint32_t pressed,uint64_t now,bool eligible){
        if(visible){
            if(pressed&(PS5_PAD_BUTTON_CIRCLE|PS5_PAD_BUTTON_OPTIONS)){
                visible=false;
                return Result::Cancelled;
            }
            if(pressed==PS5_PAD_BUTTON_CROSS){
                visible=false;
                return yes?Result::Confirmed:Result::Cancelled;
            }
            if(pressed==PS5_PAD_BUTTON_LEFT)yes=true;
            if(pressed==PS5_PAD_BUTTON_RIGHT)yes=false;
            return Result::Handled;
        }
        if(!eligible || now<firstBack || now-firstBack>WindowUs)armed=false;
        if(!pressed)return Result::Pass;
        if(!eligible || pressed!=PS5_PAD_BUTTON_CIRCLE){
            armed=false;
            return Result::Pass;
        }
        if(!armed){
            armed=true;
            firstBack=now;
            return Result::Pass;
        }
        armed=false;
        visible=true;
        yes=false;
        return Result::Opened;
    }
};

class SeekRepeat {
    static constexpr uint32_t Triggers=PS5_PAD_BUTTON_L2|PS5_PAD_BUTTON_R2;
    static constexpr uint32_t Directions=Triggers|PS5_PAD_BUTTON_LEFT|PS5_PAD_BUTTON_RIGHT;
    static constexpr uint64_t DelayUs=400000,RampUs=4000000,MinimumUs=125000;
    uint32_t held;
    uint64_t since,last;
    static uint32_t single(uint32_t buttons){
        uint32_t key=buttons&Directions;
        return key && !(key&(key-1))?key:0;
    }
public:
    // The button that opened the preview has already moved the cursor once.
    SeekRepeat(uint32_t initial,uint64_t now):held(single(initial)),since(now),last(now){}
    uint32_t update(uint32_t buttons,uint64_t now){
        const auto key=single(buttons);
        if(!key || key!=held || now<last){
            const bool changed=key!=held;
            held=key;
            since=last=now;
            return changed?key:0;
        }
        const uint64_t elapsed=now-since;
        if(elapsed<DelayUs)return 0;
        // Smoothly shorten the interval, keeping the tap distance for precision.
        const uint64_t initialUs=(key&Triggers)?250000:400000;
        const uint64_t ramp=std::min(elapsed-DelayUs,RampUs);
        const uint64_t interval=initialUs-(initialUs-MinimumUs)*ramp/RampUs;
        if(now-last<interval)return 0;
        last=now; // Never replay missed steps after a slow preview.
        return key;
    }
};
}
