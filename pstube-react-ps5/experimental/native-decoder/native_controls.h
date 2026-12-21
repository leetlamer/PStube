#pragma once
#include "seek_cursor.h"
#include "native_video_navigation.h"
#include "native_buffer_policy.h"
#include "native_remote_input.h"
#include "native_transport_layout.h"
namespace pstube_native {
class NativeControls {
    NativeRemoteInput remote;
    VideoNavigationAction (*videoNavigation)(void*,bool,bool)=nullptr;
    void (*pollArtwork)(void*)=nullptr;
    bool restorePreviousFocus=false;
    uint64_t previousAgainUntil=0;
    uint64_t nextBufferRefresh=0;int64_t lastBufferRefreshPts=-1;
    int handle=-1;Log log;uint64_t (*clockUs)();uint32_t previous=0;
    void* uiContext=nullptr;bool (*uiNotify)(void*,bool)=nullptr;
    void* dialogContext=nullptr;int (*seekDialog)(void*,bool,bool)=nullptr;int (*optionsDialog)(void*,bool)=nullptr;
    int (*automaticControl)(void*)=nullptr;bool (*transportUi)(void*,int)=nullptr;bool transportOpen=false;unsigned transportFocus=1,returnButton=1;uint64_t transportUntil=0;
    bool seekingEnabled=false,paused=false;uint64_t pauseBegin=0,heldFrames=0;bool sawAck=false;
    bool notifyUi(){return !uiNotify || uiNotify(uiContext,paused);}
    bool togglePause(MediaPcm& audio,uint64_t pictures){
        if(!audio.requestPause(!paused))return false;paused=!paused;
        if(paused){++pauses;pauseBegin=clockUs();sawAck=false;log("controller_pause_requested pictures=%llu",(unsigned long long)pictures);}
        else{++resumes;log("controller_resume pictures=%llu held_us=%llu",(unsigned long long)pictures,(unsigned long long)(clockUs()-pauseBegin));}
        return notifyUi();
    }
    int runDialog(MediaPcm& audio,uint64_t pictures,bool seek,bool forward,bool fast){
        if(!audio.requestPause(true)){failed=true;return -1;}
        uint64_t accepted=0,until=clockUs()+1000000;bool ack=false;
        while(clockUs()<until && !(ack=audio.pauseStatus(accepted)) && !audio.unhealthy())sceKernelUsleep(500);
        if(!ack || audio.unhealthy()){failed=true;return -1;}
        int action=seek?seekDialog(dialogContext,forward,fast):optionsDialog(dialogContext,paused);
        if(!readMenu(previous) || action<0 || action>5){failed=true;return -1;}
        if(action==5){if(!togglePause(audio,pictures)){failed=true;return -1;}return 0;}
        if(!action){if(!audio.requestPause(paused) || !notifyUi()){failed=true;return -1;}return 0;}
        if(action==1){++stops;if(paused)++pausedStops;}
        if(action==2 || action==3){previousAgainUntil=0;if(action==2)++forwardSeeks;else ++backwardSeeks;if(paused)++pausedSeeks;if(fast)++triggerSeeks;}
        if(action==4)++qualityChanges;
        log("controller_dialog_result action=%d paused=%d target_us=%lld",action,paused,(long long)NativeSeekDestination);return action;
    }
public:
    unsigned forwardSeeks=0,backwardSeeks=0,pausedSeeks=0,qualityChanges=0,triggerSeeks=0;
    unsigned pauses=0,resumes=0,stops=0,pausedStops=0;bool failed=false;
    void setUi(bool (*notify)(void*,bool),void* context){uiNotify=notify;uiContext=context;}
    void setVideoNavigation(VideoNavigationAction (*action)(void*,bool,bool)){
        videoNavigation=action;
        restorePreviousFocus=false;previousAgainUntil=0;
    }
    void setAutomatic(int (*action)(void*)){automaticControl=action;}
    void setTransport(bool (*render)(void*,int),void (*artwork)(void*)=nullptr){transportUi=render;pollArtwork=artwork;transportOpen=false;}
    void setDialogs(int (*seek)(void*,bool,bool),int (*options)(void*,bool),void* context){seekDialog=seek;optionsDialog=options;dialogContext=context;if(!context){setVideoNavigation(nullptr);transportUi=nullptr;pollArtwork=nullptr;automaticControl=nullptr;transportOpen=false;}}
    bool readState(uint32_t& buttons){PS5_PadData state{};int rc=handle>=0?scePadReadState(handle,&state):-1;buttons=remote.read(log);if(rc>=0 && state.connected)buttons|=state.buttons;else if(!remote.connected){failed=true;log("input_unavailable pad_rc=0x%08x remote_connected=0",unsigned(rc));return false;}return true;}
    bool readMenu(uint32_t& buttons){return readState(buttons);}
    bool remoteStopPressed()const{return remote.stopPressed();}
    void enableSeeking(){seekingEnabled=true;}
    NativeControls(Log l,uint64_t (*timer)()):log(l),clockUs(timer){}
    ~NativeControls(){close();}
    bool close(){remote.close();if(handle<0)return true;int rc=scePadClose(handle);handle=-1;log("controller_close rc=0x%08x",(unsigned)rc);return rc==0;}
    bool open(int user){int rc=scePadInit();handle=scePadGetHandle(user,0,0);if(handle<0)handle=scePadOpen(user,0,0,nullptr);log("controller_open init_rc=0x%08x handle=0x%08x user_present=%d",(unsigned)rc,(unsigned)handle,user>=0);remote.open(log);return handle>=0 || remote.available();}
    void begin(){log("controller_interactive_begin cross_pause_resume=1 circle_options_stop=1");paused=false;transportOpen=false;transportFocus=1;
#ifdef PSTUBE_NATIVE_BETA_UI
        NativeSidePanel=0;NativePanelScroll=0;
#endif
        pauseBegin=0;sawAck=false;uint32_t buttons=0;readState(buttons);previous=buttons;}
    static int poll(void* context,MediaPcm& audio,Log,uint64_t pictures){auto& self=*static_cast<NativeControls*>(context);if(!pictures)self.begin();return self.update(audio,pictures);}
    int update(MediaPcm& audio,uint64_t pictures){for(;;){if(pollArtwork && (transportOpen || (!NativeLiveMode && pictures>=30)))pollArtwork(dialogContext);if(NativePollPlaybackActions)NativePollPlaybackActions(NativeAsyncContext);if(NativeFeatureUiDirty){NativeFeatureUiDirty=false;if(transportOpen && transportUi && !transportUi(dialogContext,transportOpen?int(transportFocus):-1)){failed=true;return -1;}}uint32_t buttons=0;if(!readState(buttons))return -1;
        // Dedicated media keys must bypass focus selection and remain idempotent.
        if(remote.mediaCode==45 || (remote.mediaCode==22 && paused) || (remote.mediaCode==26 && !paused)){
            if(!togglePause(audio,pictures)){failed=true;return -1;}}
        #ifdef PSTUBE_NATIVE_BETA_UI
        audio.debugMetrics(NativeAudioBufferedMs,NativeAudioUnderruns);
#endif
        uint32_t pressed=buttons&~previous;if(buttons!=previous)log("controller_buttons pictures=%llu buttons=0x%08x pressed=0x%08x",(unsigned long long)pictures,buttons,pressed);previous=buttons;
#ifdef PSTUBE_NATIVE_BETA_UI
        if(NativeSidePanel){if(pressed&(PS5_PAD_BUTTON_CIRCLE|PS5_PAD_BUTTON_LEFT)){NativeSidePanel=0;NativePanelScroll=0;transportUntil=clockUs()+5000000;if(transportUi && !transportUi(dialogContext,transportOpen?int(transportFocus):-1)){failed=true;return -1;}pressed&=~(PS5_PAD_BUTTON_CIRCLE|PS5_PAD_BUTTON_LEFT);}else{if(NativeSidePanel==3){if(pressed&PS5_PAD_BUTTON_UP && NativeCommentSelected)--NativeCommentSelected;if(pressed&PS5_PAD_BUTTON_DOWN){if(NativeCommentSelected+1<NativeComments.size())++NativeCommentSelected;else if(!NativeCommentsContinuation.empty() && NativeQueuePlaybackAction)NativeQueuePlaybackAction(NativeAsyncContext,16);}}
            else if(pressed&PS5_PAD_BUTTON_UP && NativePanelScroll)--NativePanelScroll;if(NativeSidePanel==1 && (pressed&PS5_PAD_BUTTON_DOWN))++NativePanelScroll;if(pressed && transportUi && !transportUi(dialogContext,transportOpen?int(transportFocus):-1)){failed=true;return -1;}pressed&=~(PS5_PAD_BUTTON_UP|PS5_PAD_BUTTON_DOWN|PS5_PAD_BUTTON_RIGHT|PS5_PAD_BUTTON_SQUARE|PS5_PAD_BUTTON_CROSS);}}
#endif
        if(transportUi){
            bool changed=false;
            if(restorePreviousFocus && pictures){
                restorePreviousFocus=false;
                // Begin the second-press window when playback actually resumes.
                previousAgainUntil=clockUs()+10000000;
                transportFocus=0;transportOpen=true;transportUntil=clockUs()+5000000;
                changed=true;
            }
            bool wasOpen=transportOpen;
            if(transportOpen && !pressed && !NativeSidePanel && clockUs()>=transportUntil){transportOpen=false;changed=true;}
            if(!transportOpen && (pressed&(PS5_PAD_BUTTON_SQUARE|PS5_PAD_BUTTON_DOWN|PS5_PAD_BUTTON_UP))){
                if(transportFocus==NativeTimelineFocus)transportFocus=returnButton;
                if(!NativeLiveMode && (pressed&PS5_PAD_BUTTON_UP)){
                    returnButton=nativeTransportSecondary(transportFocus)?nativeTransportMove(transportFocus,0,-1):transportFocus;
                    transportFocus=NativeTimelineFocus;
                }
                transportOpen=true;transportUntil=clockUs()+5000000;changed=true;}
            if(transportOpen){
                if(pressed)transportUntil=clockUs()+5000000;
                if(pressed&PS5_PAD_BUTTON_UP){
                    transportFocus=nativeTransportVertical(transportFocus,-1,!NativeLiveMode,returnButton);
                    changed=true;pressed&=~PS5_PAD_BUTTON_UP;}
                if(wasOpen && (pressed&PS5_PAD_BUTTON_DOWN)){transportFocus=nativeTransportVertical(transportFocus,1,!NativeLiveMode,returnButton);changed=true;pressed&=~PS5_PAD_BUTTON_DOWN;}
                if(pressed&PS5_PAD_BUTTON_CIRCLE){transportOpen=false;changed=true;pressed&=~PS5_PAD_BUTTON_CIRCLE;}
                else if(transportFocus!=NativeTimelineFocus && (pressed&(PS5_PAD_BUTTON_LEFT|PS5_PAD_BUTTON_RIGHT))){transportFocus=nativeTransportMove(transportFocus,(pressed&PS5_PAD_BUTTON_RIGHT)?1:-1,0);changed=true;pressed&=~(PS5_PAD_BUTTON_LEFT|PS5_PAD_BUTTON_RIGHT);}
                else if(transportFocus!=NativeTimelineFocus && (pressed&PS5_PAD_BUTTON_CROSS)){
                    pressed&=~PS5_PAD_BUTTON_CROSS;log("controller_transport_selected focus=%u paused=%d",transportFocus,paused);
                    #ifdef PSTUBE_NATIVE_BETA_UI
                    if(transportFocus==11 || transportFocus==12 || transportFocus==14){NativeSidePanel=transportFocus==11?1:transportFocus==12?2:3;if(transportFocus==11 && NativeLiveMode && NativeCommunityMetrics && NativeQueuePlaybackAction &&
                        (NativeFeatures.likes.empty() || NativeFeatures.dislikes.empty() || NativeFeatures.views.empty()))
                        NativeQueuePlaybackAction(NativeAsyncContext,11);
                    if(transportFocus==14 && NativeQueuePlaybackAction && (NativeCommentsVideoId!=NativeFeaturesVideoId || NativeComments.empty()))NativeQueuePlaybackAction(NativeAsyncContext,14);NativePanelScroll=0;if(!transportUi(dialogContext,int(transportFocus))){failed=true;return -1;}if(paused)continue;return 0;}
#endif
                    if(transportFocus==15){
                        if(NativeLiveMode){NativeFeatureStatus="HDR applies to on-demand video";changed=true;}
                        else{NativeHdrEnabled=!NativeHdrEnabled;NativeHdrChanged=true;return 4;}
                    }
                    else if(transportFocus==13){NativeEndMode=(NativeEndMode+1)%3;log("native_end_mode selected=%u",NativeEndMode);changed=true;}
                    else if(transportFocus==0 || transportFocus==2){
                        const auto action=videoNavigation?videoNavigation(dialogContext,transportFocus==0,previousAgainUntil && clockUs()<=previousAgainUntil):VideoNavigationAction::Unavailable;
                        if(action==VideoNavigationAction::Restart){restorePreviousFocus=true;return 3;}
                        if(action==VideoNavigationAction::ChangeVideo)return 1;
                        changed=true;
                    }
                    else if(transportFocus==1){if(!togglePause(audio,pictures)){failed=true;return -1;}changed=true;}
                    else{if(transportFocus>=5 && NativeQueuePlaybackAction && (transportFocus==5 || transportFocus==6 || transportFocus==8 || transportFocus==10)){NativeQueuePlaybackAction(NativeAsyncContext,transportFocus);transportUntil=clockUs()+5000000;if(!transportUi(dialogContext,int(transportFocus))){failed=true;return -1;}if(paused)continue;return 0;}
                        transportOpen=false;if(!transportUi(dialogContext,-1)){failed=true;return -1;}
                        if(transportFocus>=5){NativeFeatureDestination=transportFocus;return 6;}
                        if(transportFocus==4){++stops;if(paused)++pausedStops;return 1;}
                        int action=runDialog(audio,pictures,false,false,false);if(action || failed)return action;if(paused)continue;return 0;}
                }
            }
            if(changed)log("controller_transport_focus focus=%u open=%d",transportFocus,transportOpen);
            if(changed && !transportUi(dialogContext,transportOpen?int(transportFocus):-1)){failed=true;return -1;}
            pressed&=~(PS5_PAD_BUTTON_SQUARE|PS5_PAD_BUTTON_DOWN);
        }
        if(pressed && !(pressed&PS5_PAD_BUTTON_CROSS) && !notifyUi()){failed=true;return -1;}
        if(pressed&(PS5_PAD_BUTTON_CIRCLE|PS5_PAD_BUTTON_OPTIONS)){++stops;if(paused)++pausedStops;return 1;}
        if(optionsDialog && (pressed&(PS5_PAD_BUTTON_SQUARE|PS5_PAD_BUTTON_DOWN))){int action=runDialog(audio,pictures,false,false,false);if(action || failed)return action;if(paused)continue;return 0;}
        if(!NativeLiveMode && seekingEnabled && (pressed&(PS5_PAD_BUTTON_LEFT|PS5_PAD_BUTTON_RIGHT|PS5_PAD_BUTTON_L2|PS5_PAD_BUTTON_R2))){bool forward=(pressed&(PS5_PAD_BUTTON_RIGHT|PS5_PAD_BUTTON_R2))!=0;bool fast=(pressed&(PS5_PAD_BUTTON_L2|PS5_PAD_BUTTON_R2))!=0;
            if(seekDialog){int action=runDialog(audio,pictures,true,forward,fast);if(action || failed)return action;if(paused)continue;return 0;}
            NativeFastSeek=fast;if(fast)++triggerSeeks;if(forward)++forwardSeeks;else ++backwardSeeks;if(paused)++pausedSeeks;log("controller_seek pictures=%llu direction=%s fast=%d paused=%d",(unsigned long long)pictures,forward?"forward":"backward",fast,paused);return forward?2:3;}
        if(seekingEnabled && (pressed&PS5_PAD_BUTTON_TRIANGLE)){++qualityChanges;return 4;}
        if(pressed&PS5_PAD_BUTTON_CROSS){if(!togglePause(audio,pictures)){failed=true;return -1;}if(transportUi){transportOpen=true;transportFocus=1;transportUntil=clockUs()+5000000;if(!transportUi(dialogContext,1)){failed=true;return -1;}}}
        if(!paused){if(automaticControl){int action=automaticControl(dialogContext);if(action){if(action!=2 || NativeSeekDestination<0){failed=true;return -1;}return action;}}return 0;}
        if(transportOpen && transportUi && clockUs()>=nextBufferRefresh){
            nextBufferRefresh=clockUs()+250000;
            int64_t buffered=NativeBufferedVideoUs.load(std::memory_order_relaxed);
            if(buffered!=lastBufferRefreshPts){
                lastBufferRefreshPts=buffered;
                if(!transportUi(dialogContext,int(transportFocus))){failed=true;return -1;}
            }
        }
        uint64_t accepted=0;bool ack=audio.pauseStatus(accepted);
        if(ack && !sawAck){heldFrames=accepted;sawAck=true;log("controller_pause_ack accepted_frames=%llu",(unsigned long long)accepted);}
        if((sawAck && (!ack || accepted!=heldFrames)) || audio.unhealthy() || (!sawAck && clockUs()-pauseBegin>1000000)){failed=true;log("controller_pause_guard_failed=1");return -1;}
        sceKernelUsleep(5000);
    }}
    void report(){log("controller_summary pauses=%u resumes=%u stops=%u paused_stops=%u failed=%d forward_seeks=%u backward_seeks=%u paused_seeks=%u quality_changes=%u trigger_seeks=%u",pauses,resumes,stops,pausedStops,failed,forwardSeeks,backwardSeeks,pausedSeeks,qualityChanges,triggerSeeks);}
};
}
