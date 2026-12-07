#include "native_catalog.h"
#pragma once
#include "live_sample_bytes.h"
namespace pstube_native {
inline bool (*CapturedReplayAction)(DecoderApi&,NativePresenter&,NativeControls&,Log,uint64_t(*)())=nullptr;
inline bool runPlayerMenu(DecoderApi& api,NativePresenter& presenter,NativeControls& controls,Log log,uint64_t (*clockUs)()){
    char videoId[12]="ZZYuIgDB32o";log("player_menu_diagnostic_default video_id=%s automatic_capture=0",videoId);
    int64_t resumePosition=-1;
    const char* networkResult=nullptr;
    const char* sampleResult=nullptr;
    unsigned selected=5,quality=2160,launches=0;bool lastFailed=false,allOk=true;
    while(launches<6){
        if(!presenter.playerMenu(selected,quality,videoId,lastFailed,resumePosition,selected==5?sampleResult:networkResult))return false;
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

            if(pressed&PS5_PAD_BUTTON_UP){selected=(selected+7)%8;redraw=true;}
            if(pressed&PS5_PAD_BUTTON_DOWN){selected=(selected+1)%8;redraw=true;}
            if(pressed&PS5_PAD_BUTTON_CROSS){if(selected==7){log("player_menu_exit launches=%u",launches);return allOk;}if(selected==3){quality=quality==2160?1440:2160;redraw=true;}else if(selected==4){bool changed=false;if(!pickNativeVideo(presenter,controls,videoId,changed,log,clockUs))return false;if(!controls.readMenu(previous))return false;if(changed){resumePosition=-1;lastFailed=false;}redraw=true;}
                else if(selected!=0 || resumePosition>=0)launch=true;}
            if(redraw && !presenter.playerMenu(selected,quality,videoId,lastFailed,resumePosition,selected==5?sampleResult:networkResult))return false;
            if(sceKernelUsleep(5000))return false;
        }
        ++launches;
        if(selected==6){
            YouTubeSelection source;
            source.liveUrl="https://pbs.github.io/test-streams/pbs/test-pattern/pbs-bars_av1-vp9-hevc-avc.m3u8";
            source.metadata.title="PBS 4K VP9 network test";
            source.height=2160;source.agent="PStube PS5";
            int action=0;
            lastFailed=!playNativeLive(api,presenter,source,log,clockUs,action,nullptr,nullptr,nullptr,nullptr,nullptr,nullptr,true);
            networkResult=lastFailed?"NETWORK 4K TEST FAILED - SEE PLAYBACK LOG":
                action?"NETWORK TEST STOPPED":"PASS - 3840 X 2160 VP9 WITH AUDIO";
            allOk=allOk && !lastFailed;
            continue;
        }
        if(selected==5){
            const LiveDecoderSample samples[]={{liveSample1440,sizeof(liveSample1440),2560,1440,60},
                                               {liveSample2160,sizeof(liveSample2160),3840,2160,60}};
            const auto savedLimit=NativeLiveRequestedCeiling;
            bool exitedSample=false;
            lastFailed=false;
            for(const auto& sample:samples){
                YouTubeSelection source;source.height=2160;source.metadata.title="Segmented VP9 playback test";
                int action=0;
                NativeLiveRequestedCeiling=2160;NativeLiveOfferedHeight=sample.height;NativeLiveVerificationHeight=0;
                bool played=playNativeLive(api,presenter,source,log,clockUs,action,nullptr,nullptr,nullptr,&sample);
                log("native_live_fixture_result height=%u fps=%u completed=%d exit_action=%d",sample.height,sample.fps,played && !action,action);
                lastFailed|=!played;
                if(action){exitedSample=true;break;}
            }
            sampleResult=lastFailed?"LIVE TEST FAILED - SEE LOG":exitedSample?"LIVE TEST STOPPED":"PASS - 1440P60 AND 2160P60 WITH AUDIO";
            NativeLiveRequestedCeiling=savedLimit;
            allOk=allOk && !lastFailed;
            continue;
        }
        int64_t position=selected==0?resumePosition:selected==1?0:130000000;
        log("player_menu_launch index=%u quality=%u position_us=%lld",launches,quality,(long long)position);
        int64_t lastPresented=-1;lastFailed=!probeRealYouTube(api,presenter,log,clockUs,false,quality,position,&lastPresented,videoId);
        if(!lastFailed && lastPresented>=0){resumePosition=lastPresented;log("player_menu_resume_saved position_us=%lld",(long long)resumePosition);}allOk=allOk && !lastFailed;
        log("player_menu_return index=%u ok=%d",launches,!lastFailed);
    }
    log("player_menu_launch_limit clean_exit=1 launches=%u",launches);return allOk;
}
}
