#include "native_catalog.h"
#pragma once
namespace pstube_native {
inline bool (*CapturedReplayAction)(DecoderApi&,NativePresenter&,NativeControls&,Log,uint64_t(*)())=nullptr;
inline bool runPlayerMenu(DecoderApi& api,NativePresenter& presenter,NativeControls& controls,Log log,uint64_t (*clockUs)()){
    char videoId[12]="ZZYuIgDB32o";log("player_menu_diagnostic_default video_id=%s automatic_capture=0",videoId);
    int64_t resumePosition=-1;
    unsigned selected=1,quality=2160,launches=0;bool lastFailed=false,allOk=true;
    while(launches<6){
        if(!presenter.playerMenu(selected,quality,videoId,lastFailed,resumePosition))return false;
        log("player_menu_open selected=%u quality=%u launches=%u",selected,quality,launches);
        uint32_t previous=0;if(!controls.readMenu(previous))return false;uint64_t idleUntil=clockUs()+120000000;
        bool launch=false;
        while(!launch){
            if(clockUs()>=idleUntil){log("player_menu_idle_exit=1");return allOk;}
            uint32_t buttons=0;if(!controls.readMenu(buttons))return false;uint32_t pressed=buttons&~previous;previous=buttons;
            if(pressed)idleUntil=clockUs()+120000000;
            if(pressed&(PS5_PAD_BUTTON_CIRCLE|PS5_PAD_BUTTON_OPTIONS)){log("player_menu_exit launches=%u",launches);return allOk;}
            bool redraw=false;
            if((pressed&0x8000) && CapturedReplayAction){lastFailed=!CapturedReplayAction(api,presenter,controls,log,clockUs);allOk=allOk && !lastFailed;if(!controls.readMenu(previous))return false;idleUntil=clockUs()+120000000;redraw=true;}

            if(pressed&PS5_PAD_BUTTON_UP){selected=(selected+5)%6;redraw=true;}
            if(pressed&PS5_PAD_BUTTON_DOWN){selected=(selected+1)%6;redraw=true;}
            if(pressed&PS5_PAD_BUTTON_CROSS){if(selected==5){log("player_menu_exit launches=%u",launches);return allOk;}if(selected==3){quality=quality==2160?1440:2160;redraw=true;}else if(selected==4){bool changed=false;if(!pickNativeVideo(presenter,controls,videoId,changed,log,clockUs))return false;if(!controls.readMenu(previous))return false;if(changed){resumePosition=-1;lastFailed=false;}redraw=true;}
                else if(selected!=0 || resumePosition>=0)launch=true;}
            if(redraw && !presenter.playerMenu(selected,quality,videoId,lastFailed,resumePosition))return false;
            if(sceKernelUsleep(5000))return false;
        }
        ++launches;int64_t position=selected==0?resumePosition:selected==1?0:130000000;
        log("player_menu_launch index=%u quality=%u position_us=%lld",launches,quality,(long long)position);
        int64_t lastPresented=-1;lastFailed=!probeRealYouTube(api,presenter,log,clockUs,false,quality,position,&lastPresented,videoId);
        if(!lastFailed && lastPresented>=0){resumePosition=lastPresented;log("player_menu_resume_saved position_us=%lld",(long long)resumePosition);}allOk=allOk && !lastFailed;
        log("player_menu_return index=%u ok=%d",launches,!lastFailed);
    }
    log("player_menu_launch_limit clean_exit=1 launches=%u",launches);return allOk;
}
}
