#pragma once
#include <stdint.h>
namespace pstube_native {
class NavigationRepeat {
    uint32_t held=0;uint64_t since=0,next=0;
public:
    void reset(){held=0;since=next=0;}
    uint32_t update(uint32_t direction,uint64_t now){
        if(!direction || (direction&(direction-1))){reset();return 0;}
        if(direction!=held){held=direction;since=now;next=now+450000;return direction;}
        if(now<next)return 0;next=now+(now-since>=1500000?60000:120000);return direction;
    }
};
}
