#pragma once
#include "live_recovery.h"
#include "../../src/seek_preview.h"
#include "native_jpeg.h"
#include "seek_cursor.h"
#include "native_preview_pixels.h"
#include "native_preview_request.h"
namespace pstube_native {
class NativePlaybackDialogs {
    DecoderApi& api;NativePresenter& presenter;NativeControls& controls;Log log;uint64_t (*clockUs)();
    LiveChannelArtwork liveArtwork;
    static constexpr size_t FrameWords=1920u*1080;
    bool save(DirectVideoRangeCache& saved){return saved.open((FrameWords*4+0x3fff)&~size_t(0x3fff)) && presenter.saveUiFrame(static_cast<uint32_t*>(saved.memory.address),FrameWords);}
    bool restore(const DirectVideoRangeCache& saved){return presenter.restoreUiFrame(static_cast<const uint32_t*>(saved.memory.address),FrameWords);}
public:
    NativeVideoNavigation navigation;
    static VideoNavigationAction videoAction(void* context,bool previous,bool afterRestart){
        auto& self=*static_cast<NativePlaybackDialogs*>(context);
        auto action=self.navigation.press(previous,NativeLiveMode,self.presenter.playerPosition(),afterRestart);
        if(action==VideoNavigationAction::Restart){
            NativeSeekDestination=0;
            NativeFastSeek=false;
            NativeSponsorLastEnd=-1;
            NativeFeatureStatus="Restarted · Previous again for previous video";
        }else if(action==VideoNavigationAction::Unavailable){
            NativeFeatureStatus=previous?"First video in this list":"Last video in this list";
        }
        self.log("native_video_navigation direction=%s result=%s position_us=%lld",previous?"previous":"next",
            action==VideoNavigationAction::Restart?"restart":action==VideoNavigationAction::Unavailable?"list_edge":"change",(long long)self.presenter.playerPosition());
        return action;
    }
    NativePlaybackDialogs(DecoderApi& decoder,NativePresenter& output,NativeControls& input,Log trace,uint64_t (*timer)()):api(decoder),presenter(output),controls(input),log(trace),clockUs(timer),liveArtwork(trace){}
    static void pollChannelArtwork(void* context){
        auto& self=*static_cast<NativePlaybackDialogs*>(context);
        if(!NativeLiveMode || NativeChannelImage || NativeFeatures.channelIcon.empty())return;
        self.liveArtwork.poll(NativeFeatures.channelIcon,[&](const auto& url,const auto& bytes,bool cached){
            publishChannelArtwork(self.api,url,bytes,cached,self.log);
            if(NativeChannelImage)NativeFeatureUiDirty=true;
        });
    }
    void finishChannelArtwork(){liveArtwork.finish();}
    static int seekAction(void* context,bool forward,bool fast){return static_cast<NativePlaybackDialogs*>(context)->seek(forward,fast);}
    static int optionsAction(void* context,bool){return static_cast<NativePlaybackDialogs*>(context)->quality();}
    static int automaticAction(void* context){auto& self=*static_cast<NativePlaybackDialogs*>(context);int action=nativeSponsorAction(self.presenter.playerPosition(),self.presenter.playerDuration(),NativeSeekDestination);if(action){self.log("native_sponsorblock skip=1 target_us=%lld",(long long)NativeSeekDestination);if(NativeSponsorNotices)self.presenter.sponsorNotice();}return action;}
    static bool transportAction(void* context,int focus){auto& self=*static_cast<NativePlaybackDialogs*>(context);return self.presenter.updateTransportFocus(focus);}
    int seek(bool forward,bool fast){
        NativeSeekDestination=-1;NativeSponsorLastEnd=-1;DirectVideoRangeCache saved(api,log);if(!save(saved)){log("native_seek_ui allocation_failed=1");return 0;}
        const bool paused=presenter.playerPaused();SeekCursor cursor(presenter.playerPosition(),presenter.playerDuration());cursor.move(forward,fast);
        auto storyboard=NativePreparedStoryboard;
        NativePreviewRequest request(log);std::string failedUrl,pendingUrl;uint64_t pendingSince=0;
        unsigned index=UINT32_MAX;std::string readyUrl;std::shared_ptr<smarttube::Image> image;
        auto storage=std::make_shared<DirectVideoRangeCache>(api,log);bool imageStorage=storage->open(524288);
        uint32_t previous=0;if(!controls.readMenu(previous))return -1;uint64_t now=clockUs(),lastDraw=0,heldSince=now,repeatAt=now+400000;uint32_t heldTrigger=previous&(PS5_PAD_BUTTON_L2|PS5_PAD_BUTTON_R2);int result=0;
        SeekDelay delay(now,previous!=0);
        log("native_seek_ui begin=1 fast=%d storyboard=%d position_us=%lld",fast,storyboard.valid(),(long long)cursor.position);
        for(;;){now=clockUs();uint32_t buttons=0;if(!controls.readMenu(buttons)){result=-1;break;}uint32_t pressed=buttons&~previous;previous=buttons;
            if(pressed&PS5_PAD_BUTTON_OPTIONS){result=1;break;}if(pressed&PS5_PAD_BUTTON_CIRCLE)break;
            const unsigned countdown=delay.update(now,buttons!=0);
            if((pressed&PS5_PAD_BUTTON_CROSS) || countdown==0){
                log("native_seek_commit automatic=%d idle_ms=%llu",countdown==0,(unsigned long long)((now-delay.lastInput)/1000));
                NativeSeekDestination=cursor.position;
                result=cursor.position>=presenter.playerPosition()?2:3;
                break;
            }
            if(pressed&(PS5_PAD_BUTTON_LEFT|PS5_PAD_BUTTON_RIGHT))cursor.move((pressed&PS5_PAD_BUTTON_RIGHT)!=0,false);
            if(pressed&(PS5_PAD_BUTTON_L2|PS5_PAD_BUTTON_R2))cursor.move((pressed&PS5_PAD_BUTTON_R2)!=0,true);
            uint32_t trigger=buttons&(PS5_PAD_BUTTON_L2|PS5_PAD_BUTTON_R2);
            if(trigger!=heldTrigger){heldTrigger=trigger;heldSince=now;repeatAt=now+400000;}
            if(trigger && now>=repeatAt){cursor.move((trigger&PS5_PAD_BUTTON_R2)!=0,true,now-heldSince>2000000);repeatAt=now+250000;}
            auto frame=storyboard.at(double(cursor.position)/1000000);
            // Fetch only the settled cursor's sheet; cancel stale work on movement.
            if(pendingUrl!=frame.url){request.finish();pendingUrl=frame.url;pendingSince=now;}
            request.pump();
            if(request.ready()){
                if(request.ok){unsigned width=storyboard.width*storyboard.columns,height=storyboard.height*storyboard.rows;size_t words=size_t(width)*height;
                    auto owner=std::make_shared<DirectVideoRangeCache>(api,log);
                    auto sheet=words && words<=4096u*4096 && owner->open((words*4+0x3fff)&~size_t(0x3fff))?decodeNativeJpeg(request.body.data(),request.body.size(),log,static_cast<uint32_t*>(owner->memory.address),words,owner,{},width,height,false,100,true):nullptr;
                    if(sheet){while(NativePreviewImages.size()>=4)NativePreviewImages.erase(NativePreviewImages.begin());NativePreviewImages[request.url]=std::move(sheet);}else failedUrl=request.url;
                }else failedUrl=request.url;request.joinReady();
            }
            if(storyboard.valid() && !frame.url.empty() && !NativePreviewImages.count(frame.url) && failedUrl!=frame.url && !request.busy() && now-pendingSince>=150000){
                smarttube::Request fetch;fetch.httpGet=true;fetch.url=frame.url;fetch.accept="image/jpeg";fetch.userAgent="PStube PS5";if(!request.start(fetch,false))failedUrl=frame.url;
            }
            auto found=NativePreviewImages.find(frame.url);
            if(found!=NativePreviewImages.end() && (readyUrl!=frame.url || index!=frame.index)){
                image.reset();if(imageStorage){const auto& sheet=*found->second;auto crop=frame.crop;
                    auto* pixels=static_cast<uint32_t*>(storage->memory.address);if(nativePreviewPixels(sheet,crop,pixels,480*270)){
                        image=std::make_shared<smarttube::Image>();image->width=480;image->height=270;image->externalPixels=pixels;image->externalCount=480*270;image->storageOwner=storage;}
                }readyUrl=frame.url;index=frame.index;log("native_seek_preview ready=%d index=%u cell_width=%u cached_rgb=1",image!=nullptr,index,storyboard.width);
            }
            if(now-lastDraw>=50000 || pressed){bool show=image && readyUrl==frame.url && index==frame.index;if(!restore(saved) || !presenter.showSeekPreview(cursor.position,show?image.get():nullptr,storyboard.valid()?(failedUrl==frame.url?"Preview unavailable — full video seeking available":"Loading preview…"):"Preview unavailable — full video seeking available",frame.index*storyboard.interval/1000,delay.held?0:countdown)){result=-1;break;}lastDraw=now;}
            sceKernelUsleep(5000);
        }
        if(result==2 || result==3)presenter.setPlayerTime(cursor.position);presenter.markUiHold();bool restored=restore(saved) && presenter.showPlayerUi(paused);log("native_seek_ui end=1 action=%d position_us=%lld restored=%d",result,(long long)cursor.position,restored);return restored?result:-1;
    }
    int quality(){
        DirectVideoRangeCache saved(api,log);
        if(!save(saved))return 0;
        const bool paused=presenter.playerPaused();
        unsigned selected=0,count=unsigned(NativeFormats.rows.size())+1;
        for(unsigned i=1;i<count;++i)if(NativeFormats.rows[i-1]==NativeFormats.choice)selected=i;
        uint32_t previous=0;
        if(!controls.readMenu(previous))return -1;
        int result=0;
        uint64_t lastInput=clockUs();
        bool dirty=true;
        for(;;){
            uint32_t buttons=0;
            if(!controls.readMenu(buttons)){result=-1;break;}
            uint32_t pressed=buttons&~previous;previous=buttons;
            if(pressed)lastInput=clockUs();
            if(pressed&(PS5_PAD_BUTTON_CIRCLE|PS5_PAD_BUTTON_LEFT))break;
            if(pressed&PS5_PAD_BUTTON_OPTIONS){result=1;break;}
            if(pressed&PS5_PAD_BUTTON_UP){selected=(selected+count-1)%count;dirty=true;}
            if(pressed&PS5_PAD_BUTTON_DOWN){selected=(selected+1)%count;dirty=true;}
            if(pressed&PS5_PAD_BUTTON_CROSS){
                VideoFormat row=selected?NativeFormats.rows[selected-1]:VideoFormat{};
                log("native_format_selected delivery=%d id=%u width=%u height=%u pending_status=%u segment_refused=%d",
                    int(row.delivery),row.id,row.width,row.height,selected && row==NativeFormats.verification?NativeFormats.verificationStatus:0,
                    NativeFormats.segmentRefused(row));
                if(selected && row.delivery==VideoDelivery::Listed){
                    NativeFormats.notice="YouTube listed this format without a compatible playback source.";dirty=true;
                }else if(selected && NativeFormats.segmentRefused(row)){
                    NativeFormats.notice="Video segment refused (HTTP 403). Current stream stays on.";dirty=true;
                }else if(selected && row==NativeFormats.verification){
                    NativeFeatureStatus="Continuing at "+NativeFormats.playing.label();
                    break;
                }else{
                    if(NativeFormats.selectRequiresRestart(row)){
                        NativeQualityDestination=NativeFormats.ceiling;result=4;
                        log("native_format_switch delivery=%d width=%u height=%u fps_milli=%u bitrate=%u id=%u",
                            int(row.delivery),row.width,row.height,row.milliFps,row.bitrate,row.id);
                    }
                    break;
                }
            }
            if(dirty){
                if(!restore(saved) || !presenter.showQualityMenu(selected)){result=-1;break;}
                dirty=false;
            }
            if(clockUs()-lastInput>120000000)break;
            sceKernelUsleep(5000);
        }
        presenter.markUiHold();
        if(!restore(saved) || !presenter.showPlayerUi(paused))return -1;
        return result;
    }

};
}
