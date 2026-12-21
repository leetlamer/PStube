#pragma once
#include "../../src/ps5_abi.h"
#include "../../src/tile.h"
#include "../../src/parallel_tiler.h"
#include "parallel_preview.h"
#include "frame_pacing.h"
#include "motion_reference.h"
#include "native_ui_pixels.h"
#include "loading_indicator.h"
#include "native_output.h"
#include "native_hdr10.h"
#include "player_overlay.h"
#ifdef PSTUBE_NATIVE_BETA_UI
#include "../../src/shared/app_ui.h"
#include "native_transport_view.h"
#include "transport_font.h"
#endif
#include "player_menu_view.h"
#include "native_catalog_view.h"
#ifdef PSTUBE_NATIVE_AUDIO
#include "native_audio.h"
#endif
#include <stdlib.h>
#include <string.h>
extern "C" int sceKernelMunmap(void*,size_t);
extern "C" int sceKernelUsleep(unsigned);
extern "C" int sceVideoOutGetFlipStatus(int,void*);
namespace pstube_native {
struct NativeResolutionStatus {uint32_t fullWidth=0,fullHeight=0,paneWidth=0,paneHeight=0;uint64_t refresh=0;float inches=0;uint32_t reserved[4]{};};
struct NativeOutputStatus {uint32_t resolution=0,dynamicRange=0;uint64_t refresh=0,flags=0,reserved[3]{};};
static_assert(sizeof(NativeResolutionStatus)==48 && sizeof(NativeOutputStatus)==48);
extern "C" int sceVideoOutGetResolutionStatus(int,NativeResolutionStatus*);
extern "C" int sceVideoOutGetOutputStatus(int,NativeOutputStatus*);
extern "C" int sceVideoOutSubmitChangeBufferAttribute2(int,int,PS5_VideoAttr*,void*);
class NativePresenter {
    Log log;uint64_t (*clockUs)();ParallelPreview conversion;ParallelTiler tiler;bool parallelPresentation=true,prepareBeforeDeadline=false;bool referenceOverlay=false,referencePlain=false,filteredScaling=false;
    int handle=-1;intptr_t physical=0;void* mapped=nullptr;bool allocated=false,eventAdded=false;
    struct kevent* events=nullptr;PS5_VideoBuf buffers[2]{};uint32_t* linear=nullptr;
    static constexpr unsigned Width=1920,Height=1080;
    static constexpr size_t Bytes=0x4000000;
    unsigned outputWidth=Width,outputHeight=Height,displayWidth=Width,displayHeight=Height;bool outputReadbackPending=false;
    uint32_t* nativeLinear=nullptr;uint32_t* nativeTiled=nullptr;void* nativeMapped=nullptr;intptr_t nativePhysical=0;bool nativeAllocated=false;
#ifdef PSTUBE_NATIVE_BETA_UI
    inline static TransportFont controlFont;
    NativeChapterRow chapterRow;
    bool cleanBandsSaved=false,uiSamplePending=false,transportBandsValid=false,transportBandsHdr=false,transportPanelValid=false,previousTransportBars=false;
    uint64_t skippedControlSamples=0,bandFrames=0,bandRows=0,controlsFrameUs=0,plainFrames=0,plainFrameUs=0;
    void materializeUiSample(){
        if(!uiSamplePending)return;
        nativeOutputSample(nativeLinear,outputWidth,outputHeight,linear);
        uiSamplePending=false;
    }
    // At 1080p the overlay shares the video surface. The middle of the UI
    // cache is free at this output size and can hold both covered strips.
    void copyTransportBackground(bool restore){
        auto* backup=static_cast<uint32_t*>(uiCacheMapped)+size_t(Width)*118;
        auto copy=[&](uint32_t* image,uint32_t* saved,size_t words){
            if(restore)memcpy(image,saved,words*4);
            else memcpy(saved,image,words*4);
        };
        copy(linear,backup,size_t(Width)*118);
        copy(linear+size_t(Width)*780,backup+size_t(Width)*118,size_t(Width)*300);
    }
    unsigned commentRevision=~0u,commentSelection=~0u;
    // Comments and Information share the existing 680x1080 panel cache.
    unsigned cachedPanel=0,infoScroll=0;
    smarttube::Video infoVideo;
    std::string infoDescription;
    std::weak_ptr<smarttube::Image> infoAvatar;
    uint32_t* panelMemory=nullptr;void* panelMapped=nullptr;intptr_t panelPhysical=0;bool panelAllocated=false;bool nativeVideoReady=false;void* uiCacheMapped=nullptr;intptr_t uiCachePhysical=0;bool uiCacheAllocated=false,uiCacheReady=false,uiCacheBuilding=false;
#endif
    bool hdrActive=false;
    inline static const std::string commentHelp="Up / Down to browse    Back to close";
    bool changeRange(bool hdr){
        if(!endLoading())return false;
        if(hdrActive==hdr)return true;
        auto volatile change=&sceVideoOutSubmitChangeBufferAttribute2;
        if(!change)return false;
        PS5_VideoAttr attr{};
        sceVideoOutSetBufferAttribute2(&attr,hdr?0x8100070400000000ULL:0x8000000022000000ULL,0,outputWidth,outputHeight,0,0,0);
        int rc=change(handle,0,&attr,nullptr);
        log("native_hdr_output_request pq=%d rc=0x%08x",hdr,unsigned(rc));
        if(rc)return false;
        hdrActive=hdr;outputReadbackPending=true;return true;
    }
    bool configureOutput(unsigned,unsigned=0){return true;} // Registered at the display size before the first flip.
    bool allocateNativeLinear(){if(nativeLinear)return true;constexpr size_t bytes=64u*1024*1024;int rc=sceKernelAllocateMainDirectMemory(bytes,0x20000,12,&nativePhysical);if(rc)return false;nativeAllocated=true;rc=sceKernelMapDirectMemory(&nativeMapped,bytes,0x33,0,nativePhysical,0x20000);if(rc || !nativeMapped)return false;nativeLinear=static_cast<uint32_t*>(nativeMapped);nativeTiled=nativeLinear+32u*1024*1024/4;memset(nativeTiled,0,32u*1024*1024);log("native_rgb_storage bytes=%zu cache_type=12 cpu_cached=1 tiled_staging=1",bytes);return true;}
    void tilePresentation(unsigned index,bool withUi=true,bool transportOnly=false,bool panelOnly=false){auto* destination=static_cast<uint32_t*>(buffers[index].data);
#ifndef PSTUBE_NATIVE_BETA_UI
        (void)transportOnly;(void)panelOnly;
#endif
        if(outputHeight>1080 && nativeLinear){
#ifdef PSTUBE_NATIVE_BETA_UI
            if(!nativeVideoReady){nativeOutputExpandUi(linear,outputWidth,outputHeight,nativeLinear);withUi=false;}
#endif
#ifdef PSTUBE_NATIVE_BETA_UI
            if((transportOnly || panelOnly) && uiCacheReady && nativeVideoReady && outputWidth==3840 && outputHeight==2160){
                unsigned columns=NativeSidePanel?2480u:outputWidth;
                unsigned first=transportOnly?236u:0u,last=transportOnly?1560u:2160u;
                if(parallelPresentation)tiler.rows(nativeLinear,nativeTiled,outputWidth,first,last,columns);
                else tileFrameRows(nativeLinear,nativeTiled,outputWidth,first,last,columns);
                auto* previous=static_cast<uint32_t*>(uiCacheMapped)+size_t(Width)*118;
                uint64_t begin=clockUs();
                bool valid=transportBandsValid && transportBandsHdr==hdrActive && previousTransportBars==transportOnly;
                if(transportOnly)bandRows+=nativeTransportBands(linear,previous,nativeTiled,hdrActive,valid);
                // The full cache uses rows 118..779, between the two saved transport bands.
                static_assert(418*1920+680*662<=662*1920);
                static_assert(680*1080<=662*1920);
                if(NativeSidePanel)bandRows+=nativeOpaqueRegion(linear,previous+(transportOnly?418*1920:0),nativeTiled,hdrActive,
                    valid && transportPanelValid,1240,first/2,680,(last-first)/2);
                previousTransportBars=transportOnly;
                transportPanelValid=NativeSidePanel!=0;
                overlayCompositeUs+=clockUs()-begin;transportBandsValid=true;transportBandsHdr=hdrActive;++bandFrames;
            }else
#endif
            {
#ifdef PSTUBE_NATIVE_BETA_UI
                transportBandsValid=false;
#endif
                if(parallelPresentation)tiler.frame(nativeLinear,nativeTiled,outputWidth,outputHeight);
                else tileFrameFast(nativeLinear,nativeTiled,outputWidth,outputHeight);
                if(withUi){uint64_t begin=clockUs();nativeOutputOverlay(nativeLinear,outputWidth,outputHeight,linear,nativeTiled,hdrActive);overlayCompositeUs+=clockUs()-begin;}
            }
            uint64_t copyBegin=clockUs();memcpy(destination,nativeTiled,tiledWords(outputWidth,outputHeight)*4);scanoutCopyUs+=clockUs()-copyBegin;}
        else if(parallelPresentation)tiler.frame(linear,destination,Width,Height);else tileFrameFast(linear,destination,Width,Height);
    }
    uint64_t serial=0;FramePacing pacing;uint64_t externalTarget=0;bool haveExternalTarget=false;
#ifdef PSTUBE_NATIVE_AUDIO
    NativeAudio audio;
#endif
#ifdef PSTUBE_NATIVE_BETA_UI
    bool handlingFrameWait=false;
    smarttube::Canvas* betaCanvas=nullptr;smarttube::Video betaVideo;int64_t betaDuration=0;int betaTransportFocus=-1;uint64_t sponsorNoticeUntil=0;bool sponsorNoticePending=false;bool panelSaved=false;
#endif
    PlayerOverlay overlay;unsigned sourceWidth=0,sourceHeight=0;unsigned sourceFps=60;uint64_t cadenceGaps=0;bool skipNextCadence=false;
    bool checked(const char* op,int rc) {log("present_%s rc=0x%08x",op,(unsigned)rc);return rc==0;}
    bool flip(unsigned index,bool record=true){
        int rc=sceVideoOutSubmitFlip(handle,index,1,static_cast<int64_t>(++serial));
        if(rc) {checked("submit",rc);return false;}
        struct kevent event{};int count=0;unsigned timeout=500000;
        rc=sceKernelWaitEqueue(events,&event,1,&count,&timeout);
        if(rc || count!=1) {log("present_wait rc=0x%08x count=%d",(unsigned)rc,count);return false;}
        // The event can precede scanout. Confirm our submitted marker before
        // reusing either framebuffer; fail closed on timeout or API error.
        uint64_t until=clockUs()+500000;unsigned polls=0;
        for(;;) {
            NativeFlipStatus status{};rc=sceVideoOutGetFlipStatus(handle,&status);
            if(!status.intact()) {log("present_flip_status_guard_failed=1");return false;}
            if(rc) {checked("flip_status",rc);return false;}
            if(status.marker()==static_cast<int64_t>(serial)) {if(record)++confirmedFlips;break;}
            if(!polls++ && record) ++eventEarly;
            if(clockUs()>=until) {log("present_flip_marker_timeout marker=%llu actual=%lld",(unsigned long long)serial,(long long)status.marker());return false;}
            if(sceKernelUsleep(500)!=0) return false;
        }
        return true;
    }
    LoadingIndicator loading;
    static bool loadingFrame(void* context,uint64_t elapsedUs,bool clear){
        auto& p=*static_cast<NativePresenter*>(context);
        const unsigned index=p.serial%2;
        auto* pixels=static_cast<uint32_t*>(p.buffers[index].data);
        return drawLoadingRing(pixels,Bytes/8,p.outputWidth,p.outputHeight,p.hdrActive,elapsedUs,clear) &&
               p.flip(index,false);
    }
public:
    bool beginLoading(unsigned delayUs=0){
        if(!linear || handle<0)return false;
        return loading.start(this,loadingFrame,clockUs,sceKernelUsleep,delayUs);
    }
    bool endLoading(){
        if(!loading.running())return true;
        const bool ok=loading.stop();
        log("native_loading_ring frames=%u ok=%d",loading.frameCount(),ok);
        return ok;
    }
    void configurePlayerUi(bool enabled,int64_t start,unsigned height,unsigned fps,unsigned seconds){sourceFps=fps && fps<=60?fps:60;overlay.enabled=enabled;overlay.paused=false;overlay.visibleUntil=0;overlay.sourceUs=overlay.startUs=start;
#ifdef PSTUBE_NATIVE_BETA_UI
        transportBandsValid=false;betaTransportFocus=-1;panelSaved=false;cachedPanel=0;NativeSidePanel=0;pacing.configure(sourceFps,NativeFpsCorrection);
#endif
        overlay.height=height;overlay.fps=fps;overlay.seconds=seconds;
#ifdef PSTUBE_NATIVE_BETA_UI
        uiCacheReady=false;
        if(enabled && betaCanvas && uiCacheMapped){
            controlFont.prepare(*betaCanvas);
            betaCanvas->surface({linear,Width,Height,Width});
            uiCacheBuilding=true;
            drawBetaPlayerUi(-1);
            memcpy(uiCacheMapped,linear,size_t(Width)*Height*4);
            uiCacheBuilding=false;
            uiCacheReady=true;
            betaCanvas->releaseTextCaches();
            log("player_ui_cache ready=1 before_decoder=1 bytes=%zu",size_t(Width)*Height*4);
        }
        if(enabled && betaCanvas)chapterRow.prepare(*betaCanvas,NativeFeatures.chapters);
#endif
    }
    void setPlayerTime(int64_t pts){overlay.sourceUs=pts;}
    static bool notifyPlayerUi(void* context,bool paused){return static_cast<NativePresenter*>(context)->notifyPlayerState(paused);}
    bool notifyPlayerState(bool paused){
#ifdef PSTUBE_NATIVE_BETA_UI
        if(!paused && betaCanvas && nativeVideoReady && !handlingFrameWait){
            if(overlay.paused)skipNextCadence=true;
            overlay.show(clockUs(),false);return true;
        }
#endif
        return showPlayerUi(paused);
    }
    bool showPlayerUi(bool paused){if(!overlay.enabled || !linear)return true;log("player_ui_refresh_begin paused=%d",paused);if(overlay.paused && !paused)skipNextCadence=true;overlay.show(clockUs(),paused);
#ifdef PSTUBE_NATIVE_BETA_UI
        if(betaCanvas){restorePanelBackground();drawBetaPlayerUi();drawBetaSidePanel();}else overlay.draw(linear,Width,Height,clockUs());
#else
        overlay.draw(linear,Width,Height,clockUs());
#endif
        if(!endLoading())return false;unsigned index=serial%2;
        tilePresentation(index);
        bool ok=flip(index);log("player_ui_refresh paused=%d ok=%d",paused,ok);return ok;}
    bool playerMenu(unsigned selected,unsigned quality,const char* videoId,bool lastFailed,int64_t resumePosition=-1,const char* networkResult=nullptr){
        if(!linear || !changeRange(false) || !configureOutput(1080))return false;overlay.enabled=false;drawPlayerMenu(linear,selected,quality,videoId,lastFailed,resumePosition,networkResult);
        if(!endLoading())return false;unsigned index=serial%2;tilePresentation(index);return flip(index);
    }
#ifdef PSTUBE_NATIVE_BETA_UI
    bool canCompositeTransportBands() const {
        return betaCanvas && uiCacheReady && nativeVideoReady && outputWidth==3840 &&
               outputHeight==2160 && !NativeSidePanel && NativeCaptions.empty() && !referenceOverlay;
    }
    void drawBetaPlayerUi(int focus=-2,bool convert=true,bool opaqueBandsOnly=false,int64_t chapterPosition=-1){
        if(!opaqueBandsOnly)materializeUiSample();if(focus==-2)focus=betaTransportFocus;
        if(nativeVideoReady && outputHeight<=1080 && uiCacheReady && !cleanBandsSaved){
            copyTransportBackground(false);
            cleanBandsSaved=true;
        }
        if(chapterPosition<0)chapterPosition=overlay.sourceUs;
        if(uiCacheReady && !uiCacheBuilding){
            auto* cached=static_cast<uint32_t*>(uiCacheMapped);
            chapterRow.update(*betaCanvas,cached,linear,chapterPosition);
            memcpy(linear,cached,size_t(Width)*118*4);memcpy(linear+size_t(Width)*780,cached+size_t(Width)*780,size_t(Width)*300*4);
            auto box=[&](int x,int y,int w,int h,uint32_t color){probe::rect(linear,x,y,w,h,nativeUiPixel(color),Width,Height);};
            char text[160];unsigned t=unsigned(std::max<int64_t>(0,overlay.sourceUs)/1000000),d=unsigned(std::max<int64_t>(0,betaDuration)/1000000);box(50,788,1820,40,0xff080f18);snprintf(text,sizeof(text),"%u:%02u / %u:%02u",t/60,t%60,d/60,d%60);controlFont.draw(linear,60,794,text,450,Width);
            snprintf(text,sizeof(text),"SOURCE %uX%u %uFPS %s",sourceWidth,sourceHeight,overlay.fps,NativeLiveHevc?"HEVC":NativeLiveMode && !NativeLiveVp9?"AVC":"VP9");controlFont.draw(linear,540,794,text,660,Width);
            snprintf(text,sizeof(text),"OUTPUT %uX%u %s",outputWidth,outputHeight,hdrActive?"HDR10":"SDR");controlFont.draw(linear,1260,794,text,600,Width);
            box(50,856,1820,32,0xff080f18);box(60,870,1800,8,0xff344657);int progress=nativeTimelineWidth(overlay.sourceUs,betaDuration);int buffered=nativeTimelineWidth(NativeBufferedVideoUs.load(std::memory_order_relaxed),betaDuration);if(buffered>progress)box(60+progress,870,buffered-progress,8,NativeBufferColor);box(60,870,progress,8,0xffe53935);
            if(betaDuration>0){if(NativeSponsorEnabled){const uint32_t colors[]={0xff00d400,0xffffff00,0xff00ffff,0xff0202ed,0xffcc00ff};for(const auto& range:NativeSponsorMarkers){int a=60+int(std::clamp(range.start*1000000/betaDuration,0.0,1.0)*1800),b=60+int(std::clamp(range.end*1000000/betaDuration,0.0,1.0)*1800);if(b>a)box(a,870,b-a,8,colors[std::min(4u,range.category)]);}}
                for(const auto& chapter:NativeFeatures.chapters){
                    if(chapter.startUs<=0 || chapter.startUs>=betaDuration)continue;
                    int gap=60+int(chapter.startUs*1800/betaDuration);
                    box(gap-2,869,4,10,0xff080f18);
                }
            }
            if(!NativeLiveMode && (focus==int(NativeTimelineFocus) || focus==-1))
                box(60+progress-7,860,14,28,0xffeef6ff);
            if(focus>=0 && focus<16){bool secondary=nativeTransportSecondary(focus);int column=nativeTransportColumn(focus);int x=60+column*225,y=secondary?992:914;box(x,y,209,3,0xff59b6ff);box(x,y+57,209,3,0xff59b6ff);box(x,y,3,60,0xff59b6ff);box(x+206,y,3,60,0xff59b6ff);}
            box(60,831,700,30,0xff080f18);controlFont.draw(linear,60,831,NativeFeatureStatus.empty()?"UP DOWN ROWS  CROSS SELECT":NativeFeatureStatus.c_str(),700,Width);
            const unsigned dynamicButtons[]={5,6,10,13,15};const char* dynamicLabels[]={NativeFeatures.reaction==1?"LIKED":"LIKE",NativeFeatures.reaction==-1?"DISLIKED":"DISLIKE",NativeFeatures.subscribed?"SUBSCRIBED":"SUBSCRIBE",NativeEndMode==1?"LOOP":NativeEndMode==2?"STOP AT END":"PLAY NEXT",NativeHdrEnabled?"HDR ON":"HDR OFF"};for(unsigned i=0;i<5;++i){int x=60+int(nativeTransportColumn(dynamicButtons[i]))*225;box(x+60,1003,141,40,0xff162332);controlFont.draw(linear,x+64,1013,dynamicLabels[i],137,Width);}
            if(NativeChannelImage && NativeChannelImage->data() && NativeChannelImage->width && NativeChannelImage->height){auto& image=*NativeChannelImage;for(unsigned y=0;y<40;++y)for(unsigned x=0;x<40;++x){int dx=int(x)-20,dy=int(y)-20;if(dx*dx+dy*dy<=400)linear[size_t(1002+y)*Width+72+nativeTransportColumn(7)*225+x]=nativeUiPixel(image.data()[size_t(y*image.height/40)*image.width+x*image.width/40]);}}
            if(overlay.paused){box(349,926,125,36,0xff162332);controlFont.draw(linear,349,924,"Resume",125,Width);}if(!convert){nativeUiRows(linear,Width,0,118);nativeUiRows(linear,Width,780,Height);}return;
        }
            materializeUiSample();if(focus==-2)focus=betaTransportFocus;
            auto& c=*betaCanvas;c.surface({linear,Width,Height,Width});c.rect(0,0,Width,118,0xff080f18);c.rect(0,780,Width,300,0xff080f18);
            c.text(betaVideo.title,60,22,32,0xffeef6ff,1770);c.text(betaVideo.channel,60,66,24,0xff9db4cc,880);c.text(betaVideo.views+(betaVideo.published.empty()?"":" · "+betaVideo.published),970,66,21,0xff9db4cc,890);
            char text[128];snprintf(text,sizeof(text),"%uP  %u FPS    %s",overlay.height,overlay.fps,NativeLiveMode?(NativeLiveHevc?"LIVE HEVC":NativeLiveVp9?"LIVE VP9":"LIVE AVC"):"VP9 NATIVE");c.text(text,720,794,25,0xffeef6ff,1140);drawNativeTimeline(c,overlay.sourceUs,betaDuration,!NativeLiveMode && (focus==int(NativeTimelineFocus) || focus==-1),
                uiCacheBuilding?nullptr:&chapterRow,chapterPosition);
            c.icon("lb_ic_thumb_up",{810,834,24,24});c.text(NativeFeatures.likes.empty()?"Unavailable":NativeFeatures.likes,844,831,22,0xff9db4cc,230);c.icon("lb_ic_thumb_down",{1100,834,24,24});c.text(NativeFeatures.dislikes.empty()?"Unavailable":NativeFeatures.dislikes,1134,831,22,0xff9db4cc,230);c.text(NativeFeatures.subscribers,1410,831,22,0xff9db4cc,450);
            c.text(NativeFeatureStatus.empty()?"UP / DOWN Rows · CROSS Select":NativeFeatureStatus,60,831,22,0xff9db4cc,700);
            drawNativeTransport(c,overlay.paused,focus);if(clockUs()<sponsorNoticeUntil)c.text("SponsorBlock skipped segment",900,831,23,0xff46dd82,900);
            if(convert){nativeUiRows(linear,Width,0,118);nativeUiRows(linear,Width,780,Height);}
    }
    uint32_t* panelBackup(){return panelMemory;}
    void restorePanelBackground(){if(panelSaved){auto* backup=panelBackup();if(backup)memcpy(linear,backup,size_t(Width)*Height*4);panelSaved=false;}}
    void drawBetaSidePanel(){
        if(!betaCanvas || !NativeSidePanel || !panelMemory)return;
        if(!panelSaved){memcpy(panelMemory,linear,size_t(Width)*Height*4);panelSaved=true;}
        static_assert((Width+680)*Height*sizeof(uint32_t)<=12u*1024*1024);
        auto* cache=panelMemory+size_t(Width)*Height;
        auto restore=[&](){
            for(unsigned y=0;y<Height;++y)memcpy(linear+size_t(y)*Width+1240,cache+size_t(y)*680,680*4);
        };
        auto save=[&](){
            for(unsigned y=0;y<Height;++y){
                auto* row=linear+size_t(y)*Width+1240;
                for(unsigned x=0;x<680;++x)row[x]=nativeUiPixel(row[x]);
                memcpy(cache+size_t(y)*680,row,680*4);
            }
            cachedPanel=NativeSidePanel;
        };
        if(NativeSidePanel==1){
            bool changed=cachedPanel!=1 || infoScroll!=NativePanelScroll ||
                         infoAvatar.owner_before(NativeChannelImage) || NativeChannelImage.owner_before(infoAvatar);
            auto update=[&](std::string& previous,const std::string& value){
                if(previous!=value){previous=value;changed=true;}
            };
            update(infoVideo.title,betaVideo.title.empty()?NativeFeatures.title:betaVideo.title);
            update(infoVideo.channel,betaVideo.channel.empty()?NativeFeatures.channelName:betaVideo.channel);
            update(infoVideo.views,betaVideo.views.empty()?NativeFeatures.views:betaVideo.views);
            update(infoVideo.published,betaVideo.published.empty()?NativeFeatures.published:betaVideo.published);
            update(infoVideo.subscribers,NativeFeatures.subscribers.empty()?betaVideo.subscribers:NativeFeatures.subscribers);
            update(infoVideo.likes,NativeFeatures.likes.empty()?betaVideo.likes:NativeFeatures.likes);
            update(infoVideo.dislikes,NativeFeatures.dislikes.empty()?betaVideo.dislikes:NativeFeatures.dislikes);
            update(infoDescription,NativeVideoDescription);
            if(!changed){restore();return;}
            infoAvatar=NativeChannelImage;
            betaCanvas->surface({linear,Width,Height,Width});
            smarttube::drawVideoInformation(*betaCanvas,infoVideo,infoDescription,NativeChannelImage.get(),NativePanelScroll);
            infoScroll=NativePanelScroll;
            save();
            return;
        }
        if(NativeSidePanel==3){
            if(cachedPanel==3 && commentRevision==NativeCommentRevision && commentSelection==NativeCommentSelected){
                restore();
                return;
            }
            auto& canvas=*betaCanvas;
            canvas.surface({linear,Width,Height,Width});
            canvas.rect(1240,0,680,1080,0xff101821);
            canvas.text("Comments",1270,24,38,0xfff4f6fa,620);
            canvas.text(NativeCommentsStatus,1270,83,22,0xffa2b4c8,620);
            unsigned first=NativeCommentSelected>=3?NativeCommentSelected-2:0;
            for(unsigned i=first;i<NativeComments.size() && i<first+5;++i){
                const auto& comment=NativeComments[i];
                int top=134+int(i-first)*168;
                canvas.roundedRect({1258,top,644,158},12,i==NativeCommentSelected?0xff224165:0xff172432);
                canvas.text(comment.author,1278,top+7,24,0xff9dc9ee,600);
                canvas.text(comment.text,1278,top+38,27,0xfff3f6fa,600,3);
                canvas.text(comment.likes,1278,top+132,18,0xffb8c7d6,600);
            }
            canvas.text(commentHelp,1270,1015,23,0xffc1d2e4,620);
            save();
            commentRevision=NativeCommentRevision;commentSelection=NativeCommentSelected;
            return;
        }
        probe::rect(linear,1240,0,680,1080,nativeUiPixel(0xff080f18),Width,Height);
        PlayerOverlay::text(linear,1275,40,"TECHNICAL STATS",3,Width,Height);
        char line[192];unsigned row=0;
        auto write=[&](const char* label,const char* value){char output[192];snprintf(output,sizeof(output),"%s%.48s",label,value);PlayerOverlay::text(linear,1275,120+int(row++)*56,output,2,Width,Height);};
        {snprintf(line,sizeof(line),"PLAYING %uX%u %u FPS",sourceWidth,sourceHeight,overlay.fps);write("",line);
            if(NativeLiveMode && !NativeFormats.playing.automatic())write("SOURCE: ",NativeFormats.playing.sourceDescription().c_str());
            if(NativeLiveMode && NativeLiveRequestedCeiling){
                snprintf(line,sizeof(line),"QUALITY LIMIT %uP",NativeLiveRequestedCeiling);write("",line);
                if(!NativeFormats.rows.empty()){snprintf(line,sizeof(line),"HIGHEST LISTED %uP",NativeFormats.rows.front().edge());write("",line);}
                if(NativeLivePlaylistHeight){snprintf(line,sizeof(line),"HLS PLAYLIST %uP",NativeLivePlaylistHeight);write("",line);}
                if(NativeLiveVerificationHeight && (!NativeLiveVp9 || std::min(sourceWidth,sourceHeight)<NativeLiveVerificationHeight)){snprintf(line,sizeof(line),"VP9 %uP: PLAYER CHECK %s",NativeLiveVerificationHeight,NativeLiveOfferStatus==2?"PENDING":NativeLiveOfferStatus==3?"REQUIRED":"UNAVAILABLE");write("",line);}
            }
            snprintf(line,sizeof(line),"SELECTED FORMAT %uP",overlay.height);write("",line);snprintf(line,sizeof(line),"RENDER %ux%u %s",outputWidth,outputHeight,hdrActive?"HDR10":"SDR");write("",line);snprintf(line,sizeof(line),"DISPLAY %ux%u",displayWidth,displayHeight);write("",line);write("DECODER: ",NativeLiveMode?(NativeLiveHevc?"LIVE HEVC":NativeLiveVp9?"LIVE VP9":"LIVE AVC"):"NATIVE VP9");snprintf(line,sizeof(line),"FRAMES %llu",(unsigned long long)pictures);write("",line);snprintf(line,sizeof(line),"CONVERT AVG %llu US",(unsigned long long)(pictures?convertUs/pictures:0));write("",line);snprintf(line,sizeof(line),"AUDIO BUFFER %u MS",NativeAudioBufferedMs);write("",line);write("HDR: ",hdrActive?"HDR10 PQ":"SDR");}
        PlayerOverlay::text(linear,1275,1015,"CIRCLE CLOSE",2,Width,Height);
    }
    void sponsorNotice(){sponsorNoticePending=true;}
    void markUiHold(){skipNextCadence=true;}
    int64_t playerPosition()const{return overlay.sourceUs;}
    int64_t playerDuration()const{return betaDuration;}
    unsigned playerResolution()const{return overlay.height;}
    bool playerPaused()const{return overlay.paused;}
    const std::string& playerVideoId()const{return betaVideo.id;}
    bool saveUiFrame(uint32_t* pixels,size_t words){if(!linear || !pixels || words<size_t(Width)*Height)return false;materializeUiSample();memcpy(pixels,linear,size_t(Width)*Height*4);return true;}
    bool restoreUiFrame(const uint32_t* pixels,size_t words){if(!linear || !pixels || words<size_t(Width)*Height)return false;uiSamplePending=false;memcpy(linear,pixels,size_t(Width)*Height*4);return true;}
    // The normal running path composites controls onto the next video frame.
    // While stalled, redraw from the retained frame on the display thread.
    void setHandlingFrameWait(bool active){handlingFrameWait=active;}
    bool updateTransportFocus(int focus){
        if(!betaCanvas || !linear)return false;
        if(focus<0){
            betaTransportFocus=-1;
            overlay.visibleUntil=0;
            if((!overlay.paused && !handlingFrameWait) || !nativeVideoReady)return true;
            restorePanelBackground();
            if(outputHeight<=1080 && cleanBandsSaved)copyTransportBackground(true);
            if(!endLoading())return false;unsigned index=serial%2;
            tilePresentation(index,false);
            return flip(index);
        }
        if(handlingFrameWait || overlay.paused || !nativeVideoReady)return showTransportMenu(focus);
        betaTransportFocus=focus;overlay.show(clockUs(),false);
        return true;
    }
    bool showTransportMenu(int focus){if(!betaCanvas || !linear)return false;betaTransportFocus=focus;overlay.show(clockUs(),overlay.paused);restorePanelBackground();const bool bands=canCompositeTransportBands();drawBetaPlayerUi(focus,true,bands);drawBetaSidePanel();if(!endLoading())return false;unsigned index=serial%2;tilePresentation(index,true,bands);return flip(index);}
    bool showSeekPreview(int64_t position,const smarttube::Image* image,const char* status,unsigned previewSeconds,unsigned autoSeconds){if(!betaCanvas || !linear)return false;
        drawBetaPlayerUi(-1,true,false,position);
        int cursor=nativeTimelineWidth(position,betaDuration);
        probe::rect(linear,60+cursor-3,865,6,18,nativeUiPixel(0xffeef6ff),Width,Height);
        probe::rect(linear,796,568,328,208,nativeUiPixel(0xff080f18),Width,Height);
        if(image && image->width>0 && image->height>0 && image->pixelCount()>=size_t(image->width)*image->height){const uint32_t* source=image->data();for(unsigned y=0;y<180;++y)for(unsigned x=0;x<320;++x){size_t sy=size_t(y)*image->height/180,sx=size_t(x)*image->width/320;linear[size_t(572+y)*Width+800+x]=nativeUiPixel(source[sy*image->width+sx]);}}
        else PlayerOverlay::text(linear,808,644,"PREVIEW LOADING",2,Width,Height);
        char text[128];unsigned seconds=unsigned(std::max<int64_t>(0,position)/1000000);snprintf(text,sizeof(text),"SEEK TO %u:%02u   PREVIEW %u:%02u",seconds/60,seconds%60,previewSeconds/60,previewSeconds%60);probe::rect(linear,600,756,720,26,nativeUiPixel(0xff080f18),Width,Height);int timingX=960-int(std::min<size_t>(strlen(text),60))*6;PlayerOverlay::clippedText(linear,timingX,762,text,2,720,Width,Height);
        if(!image && status){
            probe::rect(linear,600,512,720,26,nativeUiPixel(0xff080f18),Width,Height);
            PlayerOverlay::clippedText(linear,612,518,status,2,696,Width,Height);
        }
        if(autoSeconds)snprintf(text,sizeof(text),"X SEEK NOW   O CANCEL   AUTO IN %uS",autoSeconds);
        else snprintf(text,sizeof(text),"X SEEK NOW   O CANCEL");
        probe::rect(linear,600,540,720,26,nativeUiPixel(0xff080f18),Width,Height);
        PlayerOverlay::clippedText(linear,960-int(strlen(text))*6,546,text,2,720,Width,Height);
        if(!endLoading())return false;unsigned index=serial%2;tilePresentation(index);return flip(index);}
    bool showQualityMenu(unsigned selected){if(!betaCanvas || !linear)return false;materializeUiSample();betaCanvas->surface({linear,Width,Height,Width});drawNativeQualityView(*betaCanvas,selected);for(unsigned y=0;y<Height;++y)for(unsigned x=1260;x<Width;++x)linear[size_t(y)*Width+x]=nativeUiPixel(linear[size_t(y)*Width+x]);if(!endLoading())return false;unsigned index=serial%2;tilePresentation(index);return flip(index);}
    void bindBetaUi(smarttube::Canvas* canvas){betaCanvas=canvas;}
    void setBetaVideo(const smarttube::Video& video){betaVideo=video;sponsorNoticePending=false;sponsorNoticeUntil=0;}
    void updateBetaVideo(const smarttube::Video& video){if(!video.title.empty())betaVideo.title=video.title;if(!video.channel.empty())betaVideo.channel=video.channel;if(!video.views.empty())betaVideo.views=video.views;if(!video.published.empty())betaVideo.published=video.published;NativeFeatures.apply(betaVideo);}
    void setLiveVideo(bool enabled,bool vp9=false,bool hevc=false){NativeLiveHevc=enabled && hevc;NativeLiveMode=enabled;NativeLiveVp9=enabled && vp9;}
    void setBetaDuration(int64_t duration){betaDuration=duration;}
    bool beginBetaUi(smarttube::Canvas& canvas){if(!linear || !changeRange(false) || !configureOutput(1080))return false;nativeVideoReady=false;uiSamplePending=false;canvas.surface({linear,Width,Height,Width});return true;}
    bool finishBetaUi(){nativeUiRows(linear,Width,0,Height);if(!endLoading())return false;unsigned index=serial%2;tilePresentation(index);return flip(index);}
#endif
    bool completionBanner(){if(!linear)return false;overlay.enabled=false;for(size_t i=0;i<size_t(Width)*Height;++i)linear[i]=0xff000000;PlayerOverlay::text(linear,180,400,"VIDEO COMPLETE",5,Width,Height);PlayerOverlay::text(linear,180,510,"PLAY OR RESUME STARTS AGAIN FROM BEGINNING",3,Width,Height);if(!endLoading())return false;unsigned index=serial%2;tilePresentation(index);return flip(index);}
    bool replayBanner(unsigned capture,unsigned pipeline){if(!linear)return false;overlay.enabled=false;for(size_t i=0;i<size_t(Width)*Height;++i)linear[i]=0xff000000;char label[80];snprintf(label,sizeof(label),"LOCAL CAPTURE %u   PIPELINE %u",capture,pipeline);PlayerOverlay::text(linear,180,350,label,5,Width,Height);PlayerOverlay::text(linear,180,470,"SAME VIDEO BYTES   NO NETWORK   NO AUDIO",3,Width,Height);PlayerOverlay::text(linear,180,550,"CIRCLE STOPS REPLAY TESTS",3,Width,Height);if(!endLoading())return false;unsigned index=serial%2;tilePresentation(index);return flip(index);}
    bool catalogMenu(const std::vector<smarttube::Video>& videos,unsigned selected,bool loading,bool failed,unsigned category=0){if(!linear)return false;overlay.enabled=false;drawNativeCatalog(linear,videos,selected,loading,failed,category);if(!endLoading())return false;unsigned index=serial%2;tilePresentation(index);return flip(index);}
    void setFilteredScaling(bool enabled){filteredScaling=enabled;log("presentation_scaler bilinear=%d",enabled);}
    void setMotionReference(bool enabled,bool plain){referenceOverlay=enabled;referencePlain=plain;log("presentation_motion_reference enabled=%d plain=%d per_frame_pixels=8",enabled,plain);}
    void setPrepareBeforeDeadline(bool enabled){prepareBeforeDeadline=enabled;log("presentation_prepare_early enabled=%d",enabled);}
    void setParallelPresentation(bool enabled){parallelPresentation=enabled;log("presentation_mode parallel_conversion=%d parallel_tiling=%d",enabled,enabled);}
    uint64_t overlayCompositeUs=0,scanoutCopyUs=0;uint64_t pictures=0,convertUs=0,tileUs=0,waitUs=0,firstFlip=0,lastFlip=0,maxInterval=0,lateIntervals=0;
    uint64_t maxSubmitLateUs=0,submitLateOver2ms=0;
    uint64_t minInterval=UINT64_MAX,shortIntervals=0,intervalTrace[64]{};unsigned traceCount=0;
    uint64_t paceWaitUs=0,maxLateUs=0,confirmedFlips=0,eventEarly=0;
    NativePresenter(Log logger,uint64_t (*timer)()):log(logger),clockUs(timer)
#ifdef PSTUBE_NATIVE_AUDIO
        ,audio(logger,timer)
#endif
        {}
    ~NativePresenter(){close();}
    bool open() {
        // Read imported pointer at runtime: unresolved optional modules must not
        // become an indirect call through address zero.
        auto volatile videoOpen=&sceVideoOutOpen;
        if(!videoOpen) {log("present_videoout_import_missing=1");return false;}
        handle=videoOpen(PS5_USER_ID_SYSTEM,0,0,nullptr);log("present_open handle=0x%08x",(unsigned)handle);
        if(handle<0) return false;
        auto volatile resolution=&sceVideoOutGetResolutionStatus;if(resolution){NativeResolutionStatus status{};int rc=resolution(handle,&status);log("native_display_resolution rc=0x%08x full=%ux%u pane=%ux%u refresh=%llu",(unsigned)rc,status.fullWidth,status.fullHeight,status.paneWidth,status.paneHeight,(unsigned long long)status.refresh);if(!rc && status.fullWidth>=1920 && status.fullWidth<=7680 && status.fullHeight>=1080 && status.fullHeight<=4320){displayWidth=status.fullWidth;displayHeight=status.fullHeight;NativeLiveScreen={displayWidth,displayHeight};}}
        bool hdrDisplay=false;auto volatile output=&sceVideoOutGetOutputStatus;if(output){NativeOutputStatus status{};int rc=output(handle,&status);hdrDisplay=!rc && (status.dynamicRange==2 || (status.flags&1));log("native_display_hdr_status rc=0x%08x dynamic_range=%u flags=%llu",(unsigned)rc,status.dynamicRange,(unsigned long long)status.flags);}
        if(!checked("allocate",sceKernelAllocateMainDirectMemory(Bytes,0x20000,3,&physical))) return false;allocated=true;
        if(!checked("map",sceKernelMapDirectMemory(&mapped,Bytes,0x33,0,physical,0x20000))) return false;
        if(tiledWords(Width,Height)*4>Bytes/2 || PS5_TilePixel(Width-1,Height-1,Width)>=Bytes/8) return false;
        memset(mapped,0,Bytes);buffers[0].data=mapped;buffers[1].data=static_cast<char*>(mapped)+Bytes/2;
        if(!checked("queue",sceKernelCreateEqueue(&events,"PStube native presentation"))) return false;
        if(!checked("event",sceVideoOutAddFlipEvent(events,handle,nullptr))) return false;eventAdded=true;
        if(!checked("rate",sceVideoOutSetFlipRate(handle,0))) return false;
        auto preferred=nativeOutputSize(displayHeight,displayWidth,displayHeight);outputWidth=preferred.width;outputHeight=preferred.height;if(outputHeight>1080 && !allocateNativeLinear())return false;
        if(tiledWords(outputWidth,outputHeight)*4>Bytes/2 || PS5_TilePixel(outputWidth-1,outputHeight-1,outputWidth)>=Bytes/8)return false;
        PS5_VideoAttr attr{};sceVideoOutSetBufferAttribute2(&attr,0x8000000022000000ULL,0,outputWidth,outputHeight,0,0,0);int registered=sceVideoOutRegisterBuffers2(handle,0,0,buffers,2,&attr,0,nullptr);
        log("native_output_register width=%u height=%u rc=0x%08x initial_registration=1",outputWidth,outputHeight,(unsigned)registered);
        if(registered && outputHeight>1080){outputWidth=Width;outputHeight=Height;sceVideoOutSetBufferAttribute2(&attr,0x8000000022000000ULL,0,Width,Height,0,0,0);registered=sceVideoOutRegisterBuffers2(handle,0,0,buffers,2,&attr,0,nullptr);log("native_output_register_fallback rc=0x%08x",(unsigned)registered);}if(registered)return false;NativeHdrEligible=hdrDisplay && outputHeight>1080;
#ifdef PSTUBE_NATIVE_BETA_UI
        int panelRc=sceKernelAllocateMainDirectMemory(12u*1024*1024,0x20000,12,&panelPhysical);panelAllocated=!panelRc;if(!panelRc)panelRc=sceKernelMapDirectMemory(&panelMapped,12u*1024*1024,0x33,0,panelPhysical,0x20000);panelMemory=panelRc?nullptr:static_cast<uint32_t*>(panelMapped);log("native_panel_storage ready=%d direct=1 rc=0x%08x",panelMemory!=nullptr,(unsigned)panelRc);if(!panelMemory)return false;
        int cacheRc=sceKernelAllocateMainDirectMemory(8u*1024*1024,0x20000,12,&uiCachePhysical);uiCacheAllocated=!cacheRc;if(!cacheRc)cacheRc=sceKernelMapDirectMemory(&uiCacheMapped,8u*1024*1024,0x33,0,uiCachePhysical,0x20000);log("native_ui_cache_storage ready=%d rc=0x%08x",uiCacheMapped!=nullptr,(unsigned)cacheRc);if(!uiCacheMapped)return false;
#endif
        linear=static_cast<uint32_t*>(malloc(size_t(Width)*Height*4));
        log("present_ready=%d output=%ux%u display=%ux%u recovery_mode=0 cpu_rgb_cache_type=12 color_conversion=cpu bt709_limited=1",linear!=nullptr,outputWidth,outputHeight,displayWidth,displayHeight);
        if(linear){tiler.start(256*1024,2);log("present_parallel_tiling workers=%u worker_stack_bytes=262144",tiler.workerCount());}
        if(linear)log("present_parallel_conversion worker_started=%d worker_stack_bytes=262144 serial_fallback=1",conversion.start());
        if(linear) checked("hide_splash",sceSystemServiceHideSplashScreen());
        return linear!=nullptr;
    }
    void resetMetrics(){
#ifdef PSTUBE_NATIVE_BETA_UI
        skippedControlSamples=bandRows=bandFrames=controlsFrameUs=plainFrames=plainFrameUs=0;
#endif
        overlayCompositeUs=scanoutCopyUs=0;cadenceGaps=0;skipNextCadence=false;pictures=convertUs=tileUs=waitUs=firstFlip=lastFlip=maxInterval=lateIntervals=0;
        paceWaitUs=maxLateUs=confirmedFlips=eventEarly=0;minInterval=UINT64_MAX;shortIntervals=0;traceCount=0;maxSubmitLateUs=submitLateOver2ms=0;pacing.reset();}
    void setTarget(uint64_t deadline){externalTarget=deadline;haveExternalTarget=true;}
    bool frame(const SceVideodec2OutputInfo& out) {
        bool p010=out.pitch && out.pitch_bytes==2*out.pitch;
        if(!linear || (p010 && outputHeight<=1080) || (!p010 && (out.frame_format || (out.pitch_bytes && out.pitch_bytes!=out.pitch)))) return false;sourceWidth=out.width;sourceHeight=out.height;
#ifdef PSTUBE_NATIVE_AUDIO
        if(!pictures && !audio.start()) return false;
#endif
        if(!configureOutput(out.height,out.width))return false;
        uint64_t now=clockUs(),target=haveExternalTarget?externalTarget:pacing.deadline(now);haveExternalTarget=false;
        auto waitForTarget=[&](){
            uint64_t waitBegin=clockUs();now=waitBegin;
            while(now<target){unsigned delay=static_cast<unsigned>(target-now);if(delay>2000)delay=2000;
                if(sceKernelUsleep(delay)!=0){log("present_pacing_sleep_failed=1");return false;}
                uint64_t next=clockUs();if(next<=now){log("present_pacing_clock_stalled=1");return false;}now=next;
            }
            paceWaitUs+=now-waitBegin;if(now>target && now-target>maxLateUs)maxLateUs=now-target;return true;
        };
        if(!prepareBeforeDeadline && !waitForTarget())return false;
        uint64_t begin=clockUs();

        uint32_t* videoOutput=outputHeight>1080?nativeLinear:linear;const bool filter=filteredScaling && (out.width>outputWidth || out.height>outputHeight);
        bool convertedOk;
        if(parallelPresentation){
            convertedOk=conversion.frame(static_cast<const uint8_t*>(out.buffer),out.buffer_size,out.width,out.height,
                p010?out.pitch_bytes:out.pitch,videoOutput,size_t(outputWidth)*outputHeight,outputWidth,outputHeight,filter,p010);
        }else if(p010){
            convertedOk=renderNative10Bit(out.buffer,out.buffer_size,out.width,out.height,out.pitch_bytes,videoOutput,outputWidth,outputHeight);
        }else{
            convertedOk=(filter?previewNv12Filtered:previewNv12)(static_cast<const uint8_t*>(out.buffer),out.buffer_size,
                out.width,out.height,out.pitch,videoOutput,size_t(outputWidth)*outputHeight,outputWidth,outputHeight,0,0);
        }
        #ifdef PSTUBE_NATIVE_BETA_UI
        nativeVideoReady=convertedOk;cleanBandsSaved=false;
#endif
        #ifdef PSTUBE_NATIVE_BETA_UI
        uiSamplePending=convertedOk && outputHeight>1080;
        // Full-screen HDR can go straight to scanout. Sample the current picture
        // only when a controller action, capture or visible overlay needs it.
        if(!betaCanvas || referenceOverlay || ((sponsorNoticePending || overlay.visible(clockUs())) && !canCompositeTransportBands()) ||
           !NativeCaptions.empty() || NativeSidePanel || clockUs()<NativeToastUntil)materializeUiSample();
#else
        if(convertedOk && outputHeight>1080)nativeOutputSample(nativeLinear,outputWidth,outputHeight,linear);
#endif
        if(!convertedOk || !changeRange(p010))return false;
        if(referenceOverlay && !drawMotionReference(linear,size_t(Width)*Height,Width,Height,pictures,referencePlain))return false;
#ifdef PSTUBE_NATIVE_AUDIO
        if(referenceOverlay && syncFlashFrame(pictures)) for(unsigned y=32;y<160;++y) for(unsigned x=32;x<160;++x) linear[size_t(y)*Width+x]=0xffffffff;
#endif
#ifdef PSTUBE_NATIVE_BETA_UI
        panelSaved=false;
        if(sponsorNoticePending){sponsorNoticeUntil=clockUs()+3000000;overlay.show(clockUs(),overlay.paused);sponsorNoticePending=false;}
        bool drewControls=betaCanvas && overlay.visible(clockUs());
        if(drewControls){
            const bool opaqueBands=canCompositeTransportBands();
            if(opaqueBands && uiSamplePending)++skippedControlSamples;
            drawBetaPlayerUi(-2,true,opaqueBands);
        }else if(!betaCanvas)overlay.draw(linear,Width,Height,clockUs());
        if(betaCanvas && !NativeCaptions.empty()){auto subtitle=smarttube::captionAt(NativeCaptions,unsigned(std::clamp<int64_t>(overlay.sourceUs/1000,0,UINT32_MAX)));if(!subtitle.empty()){auto& c=*betaCanvas;c.surface({linear,Width,Height,Width});int y=overlay.visible(clockUs())?636:920;c.rect(200,y,1520,112,0xff080f18);c.text(subtitle,225,y+12,32,0xffeef6ff,1470,2);nativeUiRows(linear,Width,y,y+112);}}
#else
        overlay.draw(linear,Width,Height,clockUs());
#endif
#ifdef PSTUBE_NATIVE_BETA_UI
        if(betaCanvas && clockUs()<NativeToastUntil && !NativeFeatureStatus.empty() && !overlay.visible(clockUs())){betaCanvas->surface({linear,Width,Height,Width});betaCanvas->rect(450,840,1020,62,0xff080f18);betaCanvas->text(NativeFeatureStatus,475,852,26,0xffeef6ff,970);for(unsigned y=840;y<902;++y)for(unsigned x=450;x<1470;++x)linear[size_t(y)*Width+x]=nativeUiPixel(linear[size_t(y)*Width+x]);}
#endif
#ifdef PSTUBE_NATIVE_BETA_UI
        if(betaCanvas)drawBetaSidePanel();
#endif
        uint64_t converted=clockUs();if(!endLoading())return false;unsigned index=serial%2;bool withUi=referenceOverlay || overlay.visible(clockUs());
#ifdef PSTUBE_NATIVE_BETA_UI
        withUi=withUi || !NativeCaptions.empty() || NativeSidePanel || clockUs()<NativeToastUntil;
#endif
        bool fastControls=false,fastPanel=false;
#ifdef PSTUBE_NATIVE_BETA_UI
        fastControls=drewControls && withUi && !referenceOverlay && NativeCaptions.empty();
        fastPanel=betaCanvas && !drewControls && NativeSidePanel && !referenceOverlay && NativeCaptions.empty() && clockUs()>=NativeToastUntil;
#endif
        tilePresentation(index,withUi,fastControls,fastPanel);
        uint64_t tiled=clockUs();
#ifdef PSTUBE_NATIVE_BETA_UI
        if((fastControls || fastPanel) && transportBandsValid)controlsFrameUs+=tiled-begin;
        if(!withUi){++plainFrames;plainFrameUs+=tiled-begin;}
#endif
        if(prepareBeforeDeadline && !waitForTarget())return false;
        uint64_t submitBegin=clockUs(),submitLate=submitBegin>target?submitBegin-target:0;
        if(submitLate>maxSubmitLateUs)maxSubmitLateUs=submitLate;if(submitLate>2000)++submitLateOver2ms;
        if(!flip(index))return false;
        if(outputReadbackPending || pictures==0){
            if(hdrActive && outputReadbackPending){
                auto volatile getRange=&sceVideoOutGetOutputStatus;
                NativeOutputStatus range{};
                int rc=getRange?getRange(handle,&range):-1;
                log("native_hdr_first_flip status_rc=0x%08x dynamic_range=%u source_bits=10",unsigned(rc),range.dynamicRange);
                if(!rc && range.dynamicRange==1){changeRange(false);return false;}
            }
            outputReadbackPending=false;auto volatile get=&sceVideoOutGetResolutionStatus;if(get){NativeResolutionStatus status{};int rc=get(handle,&status);log("native_output_confirm render=%ux%u display=%ux%u rc=0x%08x source=%ux%u hdr=%d",outputWidth,outputHeight,status.fullWidth,status.fullHeight,(unsigned)rc,out.width,out.height,hdrActive);}}
        uint64_t flipped=clockUs();convertUs+=converted-begin;tileUs+=tiled-converted;waitUs+=flipped-submitBegin;
        if(lastFlip) {uint64_t interval=flipped-lastFlip;if(interval<minInterval)minInterval=interval;if(interval<12000)++shortIntervals;if(traceCount<64)intervalTrace[traceCount++]=interval;if(interval>maxInterval) maxInterval=interval;if(interval>25000) ++lateIntervals;if(!skipNextCadence && interval>cadenceGapThreshold(sourceFps))++cadenceGaps;skipNextCadence=false;}
        else firstFlip=flipped;
        lastFlip=flipped;++pictures;return true;
    }
    static bool consume(void* context,const SceVideodec2OutputInfo& out) {
        return static_cast<NativePresenter*>(context)->frame(out);
    }
    bool finishAudio() {
#ifdef PSTUBE_NATIVE_AUDIO
        return audio.finish();
#else
        return true;
#endif
    }
    void report(unsigned width,unsigned height) {
        log("presentation_source_cadence fps=%u gap_threshold_us=%llu intervals_over_threshold=%llu controller_resume_excluded=1",sourceFps,(unsigned long long)cadenceGapThreshold(sourceFps),(unsigned long long)cadenceGaps);
#ifdef PSTUBE_NATIVE_AUDIO
        log("native_av_alignment video_frames=%llu first_video_marker_us=%llu first_audio_submit_us=%llu estimated_start_delta_us=%lld physical_dac_latency_measured=0",
            (unsigned long long)pictures,(unsigned long long)firstFlip,(unsigned long long)audio.firstOutput(),
            (long long)firstFlip-(long long)audio.firstOutput());
#endif
        log("presentation_submission prepare_early=%d max_late_us=%llu late_over_2ms=%llu",prepareBeforeDeadline,(unsigned long long)maxSubmitLateUs,(unsigned long long)submitLateOver2ms);
        log("presentation_cadence min_interval_us=%llu intervals_under_12ms=%llu trace_count=%u",(unsigned long long)(minInterval==UINT64_MAX?0:minInterval),(unsigned long long)shortIntervals,traceCount);
        for(unsigned i=0;i<traceCount;i+=8)log("presentation_intervals base=%u us=%llu,%llu,%llu,%llu,%llu,%llu,%llu,%llu",i,(unsigned long long)intervalTrace[i],(unsigned long long)intervalTrace[i+1],(unsigned long long)intervalTrace[i+2],(unsigned long long)intervalTrace[i+3],(unsigned long long)intervalTrace[i+4],(unsigned long long)intervalTrace[i+5],(unsigned long long)intervalTrace[i+6],(unsigned long long)intervalTrace[i+7]);
#ifdef PSTUBE_NATIVE_BETA_UI
        log("presentation_controls cached_frames=%llu updated_rows=%llu controls_prepare_us=%llu plain_frames=%llu plain_prepare_us=%llu skipped_full_samples=%llu",(unsigned long long)bandFrames,(unsigned long long)bandRows,(unsigned long long)controlsFrameUs,(unsigned long long)plainFrames,(unsigned long long)plainFrameUs,(unsigned long long)skippedControlSamples);
#endif
        log("presentation_overlay total_us=%llu fast_4k=1 included_in_tile_us=1",(unsigned long long)overlayCompositeUs);log("presentation_scanout_copy total_us=%llu included_in_tile_us=1 cached_tiling=1",(unsigned long long)scanoutCopyUs);log("presentation_result input=%ux%u output=%ux%u pictures=%llu convert_us=%llu tile_us=%llu flip_wait_us=%llu displayed_span_us=%llu max_interval_us=%llu intervals_over_25ms=%llu cpu_conversion=1 audio=%u pacing_fps=%u pace_wait_us=%llu max_late_us=%llu confirmed_flips=%llu early_events=%llu",
            width,height,outputWidth,outputHeight,(unsigned long long)pictures,(unsigned long long)convertUs,(unsigned long long)tileUs,
            (unsigned long long)waitUs,(unsigned long long)(lastFlip-firstFlip),(unsigned long long)maxInterval,(unsigned long long)lateIntervals,
#if defined(PSTUBE_NATIVE_AUDIO) || defined(PSTUBE_NATIVE_MEDIA)
            1u,
#else
            0u,
#endif
            sourceFps,(unsigned long long)paceWaitUs,(unsigned long long)maxLateUs,(unsigned long long)confirmedFlips,(unsigned long long)eventEarly);
    }
    void close() {
        endLoading();
        conversion.close();tiler.close();
        if(eventAdded) {checked("remove_event",sceVideoOutDeleteFlipEvent(events,handle));eventAdded=false;}
        if(handle>=0) {sceVideoOutClose(handle);handle=-1;}
        if(events) {checked("delete_queue",sceKernelDeleteEqueue(events));events=nullptr;}
        if(mapped) {checked("unmap",sceKernelMunmap(mapped,Bytes));mapped=nullptr;}
        if(allocated) {checked("release",sceKernelReleaseDirectMemory(physical,Bytes));allocated=false;}
        if(nativeMapped){checked("native_rgb_unmap",sceKernelMunmap(nativeMapped,64u*1024*1024));nativeMapped=nullptr;nativeLinear=nullptr;nativeTiled=nullptr;}
        if(nativeAllocated){checked("native_rgb_release",sceKernelReleaseDirectMemory(nativePhysical,64u*1024*1024));nativeAllocated=false;}
#ifdef PSTUBE_NATIVE_BETA_UI
        if(uiCacheMapped){checked("ui_cache_unmap",sceKernelMunmap(uiCacheMapped,8u*1024*1024));uiCacheMapped=nullptr;}if(uiCacheAllocated){checked("ui_cache_release",sceKernelReleaseDirectMemory(uiCachePhysical,8u*1024*1024));uiCacheAllocated=false;}
        if(panelMapped){checked("panel_unmap",sceKernelMunmap(panelMapped,12u*1024*1024));panelMapped=nullptr;panelMemory=nullptr;}if(panelAllocated){checked("panel_release",sceKernelReleaseDirectMemory(panelPhysical,12u*1024*1024));panelAllocated=false;}
#endif
        free(linear);linear=nullptr;
    }
};
}
