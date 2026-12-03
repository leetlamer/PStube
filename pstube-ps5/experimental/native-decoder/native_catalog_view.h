#pragma once
#include "player_overlay.h"
#include "../../src/shared/core.h"
namespace pstube_native {
inline void drawNativeCatalog(uint32_t* pixels,const std::vector<smarttube::Video>& videos,unsigned selected,bool loading,bool failed,unsigned category=0){
    constexpr unsigned W=1920,H=1080;for(size_t i=0;i<size_t(W)*H;++i)pixels[i]=0xff000000;
    PlayerOverlay::text(pixels,100,80,"PSTUBE VIDEO PICKER",6,W,H);
    PlayerOverlay::text(pixels,100,160,loading?"LOADING RESULTS   CIRCLE CANCEL":failed?"RESULTS UNAVAILABLE   CIRCLE BACK":"UP DOWN SELECT   CROSS CHOOSE   CIRCLE BACK",3,W,H);
    const char* categories[]={"NATURE","MUSIC","GAMING"};PlayerOverlay::text(pixels,1150,90,categories[category%3],4,W,H);
    unsigned first=selected/6*6;
    for(unsigned row=0;row<6 && first+row<videos.size();++row){unsigned i=first+row;int y=240+static_cast<int>(row)*110;probe::rect(pixels,100,y,1720,94,i==selected?0xff60320f:0xff201811,W,H);
        std::string title=videos[i].title.substr(0,88),channel=videos[i].channel.substr(0,90);
        PlayerOverlay::text(pixels,130,y+16,title.c_str(),3,W,H);PlayerOverlay::text(pixels,130,y+57,channel.c_str(),2,W,H);
    }
    char count[80];snprintf(count,sizeof(count),"RESULTS %u   L1 R1 CATEGORY   QUALITY IS A MAXIMUM",static_cast<unsigned>(videos.size()));PlayerOverlay::text(pixels,100,970,count,3,W,H);
}
}
