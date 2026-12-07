#pragma once
#include "player_overlay.h"
namespace pstube_native {
inline void drawPlayerMenu(uint32_t* linear,unsigned selected,unsigned quality,const char* videoId,bool lastFailed,int64_t resumePosition=-1,const char* testResult=nullptr){
    constexpr unsigned Width=1920,Height=1080;
        if(!linear)return;for(size_t i=0;i<size_t(Width)*Height;++i)linear[i]=0xff000000;
        PlayerOverlay::text(linear,100,100,"PSTUBE",8,Width,Height);
        PlayerOverlay::text(linear,100,190,"PLAYBACK DIAGNOSTICS",4,Width,Height);
        const char* rows[]={resumePosition>=0?"RESUME":"RESUME UNAVAILABLE","PLAY FROM BEGINNING","PLAY FROM TEST POSITION","QUALITY","BROWSE TEST VIDEOS","TEST 1440P + 2160P LIVE PLAYBACK","TEST NETWORK 4K VP9 (PBS)","EXIT"};
        for(unsigned i=0;i<8;++i){int y=240+static_cast<int>(i)*69;probe::rect(linear,100,y,1720,64,i==selected?0xff60320f:0xff201811,Width,Height);if(i==selected)probe::rect(linear,100,y,6,64,0xffff9f22,Width,Height);PlayerOverlay::text(linear,140,y+22,rows[i],4,Width,Height);}
        char qualityText[48];snprintf(qualityText,sizeof(qualityText),"%uP NATIVE VP9",quality);PlayerOverlay::text(linear,1100,469,qualityText,4,Width,Height);
        if(resumePosition>=0){char time[32];unsigned t=static_cast<unsigned>(resumePosition/1000000);snprintf(time,sizeof(time),"%02u:%02u",t/60,t%60);PlayerOverlay::text(linear,1100,262,time,4,Width,Height);}
        PlayerOverlay::text(linear,100,810,"UP DOWN SELECT   CROSS OPEN   CIRCLE EXIT   SQUARE REPLAY",3,Width,Height);
        PlayerOverlay::text(linear,100,870,((selected==5 || selected==6) && testResult)?testResult:lastFailed?"PLAYBACK FAILED   TRY ANOTHER QUALITY":(selected==6?"TEN SECONDS OF 4K VP9 FROM PBS OVER HTTPS":selected==5?"TWO LOCAL HLS CLIPS WITH VP9 VIDEO AND AUDIO":"STOP RETURNS HERE"),3,Width,Height);
        PlayerOverlay::text(linear,100,930,"TEST VIDEO",3,Width,Height);PlayerOverlay::text(linear,320,930,videoId,3,Width,Height);
}
}
