#pragma once
#include "../../src/ps5_abi.h"
#include "../../src/tile.h"
#include "../../src/parallel_tiler.h"
#include "parallel_preview.h"
#include "frame_pacing.h"
#include "motion_reference.h"
#include "native_ui_pixels.h"
#include "player_overlay.h"
#ifdef PSTUBE_NATIVE_BETA_UI
#include "../../src/shared/app_ui.h"
#include "native_transport_view.h"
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
class NativePresenter {
    Log log;uint64_t (*clockUs)();ParallelPreview conversion;ParallelTiler tiler;bool parallelPresentation=true,prepareBeforeDeadline=false;bool referenceOverlay=false,referencePlain=false,filteredScaling=false;
    int handle=-1;intptr_t physical=0;void* mapped=nullptr;bool allocated=false,eventAdded=false;
    struct kevent* events=nullptr;PS5_VideoBuf buffers[2]{};uint32_t* linear=nullptr;
    static constexpr unsigned Width=1920,Height=1080;
    static constexpr size_t Bytes=0x4000000;
    uint64_t serial=0;FramePacing pacing;uint64_t externalTarget=0;bool haveExternalTarget=false;
#ifdef PSTUBE_NATIVE_AUDIO
    NativeAudio audio;
#endif
#ifdef PSTUBE_NATIVE_BETA_UI
    smarttube::Canvas* betaCanvas=nullptr;smarttube::Video betaVideo;int64_t betaDuration=0;int betaTransportFocus=-1;uint64_t sponsorNoticeUntil=0;bool sponsorNoticePending=false;bool panelSaved=false;
#endif
    PlayerOverlay overlay;unsigned sourceFps=60;uint64_t cadenceGaps=0;bool skipNextCadence=false;
    bool checked(const char* op,int rc) {log("present_%s rc=0x%08x",op,(unsigned)rc);return rc==0;}
    bool flip(unsigned index){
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
            if(status.marker()==static_cast<int64_t>(serial)) {++confirmedFlips;break;}
            if(!polls++) ++eventEarly;
            if(clockUs()>=until) {log("present_flip_marker_timeout marker=%llu actual=%lld",(unsigned long long)serial,(long long)status.marker());return false;}
            if(sceKernelUsleep(500)!=0) return false;
        }
        return true;
    }
public:
    void configurePlayerUi(bool enabled,int64_t start,unsigned height,unsigned fps,unsigned seconds){sourceFps=fps && fps<=60?fps:60;overlay.enabled=enabled;overlay.paused=false;overlay.visibleUntil=0;overlay.sourceUs=overlay.startUs=start;
#ifdef PSTUBE_NATIVE_BETA_UI
        betaTransportFocus=-1;panelSaved=false;NativeSidePanel=0;pacing.configure(sourceFps,NativeFpsCorrection);
#endif
        overlay.height=height;overlay.fps=fps;overlay.seconds=seconds;}
    void setPlayerTime(int64_t pts){overlay.sourceUs=pts;}
    static bool notifyPlayerUi(void* context,bool paused){return static_cast<NativePresenter*>(context)->showPlayerUi(paused);}
    bool showPlayerUi(bool paused){if(!overlay.enabled || !linear)return true;if(overlay.paused && !paused)skipNextCadence=true;overlay.show(clockUs(),paused);
#ifdef PSTUBE_NATIVE_BETA_UI
        if(betaCanvas){restorePanelBackground();drawBetaPlayerUi();drawBetaSidePanel();}else overlay.draw(linear,Width,Height,clockUs());
#else
        overlay.draw(linear,Width,Height,clockUs());
#endif
        unsigned index=serial%2;
        if(parallelPresentation)tiler.frame(linear,static_cast<uint32_t*>(buffers[index].data),Width,Height);else tileFrameFast(linear,static_cast<uint32_t*>(buffers[index].data),Width,Height);
        bool ok=flip(index);log("player_ui_refresh paused=%d ok=%d",paused,ok);return ok;}
    bool playerMenu(unsigned selected,unsigned quality,const char* videoId,bool lastFailed,int64_t resumePosition=-1){
        if(!linear)return false;overlay.enabled=false;drawPlayerMenu(linear,selected,quality,videoId,lastFailed,resumePosition);
        unsigned index=serial%2;if(parallelPresentation)tiler.frame(linear,static_cast<uint32_t*>(buffers[index].data),Width,Height);else tileFrameFast(linear,static_cast<uint32_t*>(buffers[index].data),Width,Height);return flip(index);
    }
#ifdef PSTUBE_NATIVE_BETA_UI
    void drawBetaPlayerUi(int focus=-2,bool convert=true){
            if(focus==-2)focus=betaTransportFocus;
            auto& c=*betaCanvas;c.surface({linear,Width,Height,Width});c.rect(0,0,Width,118,0xff080f18);c.rect(0,780,Width,300,0xff080f18);
            c.text(betaVideo.title,60,22,32,0xffeef6ff,1770);c.text(betaVideo.channel,60,66,24,0xff9db4cc,880);c.text(betaVideo.views+(betaVideo.published.empty()?"":" · "+betaVideo.published),970,66,21,0xff9db4cc,890);
            char text[128];snprintf(text,sizeof(text),"%uP  %u FPS    %s",overlay.height,overlay.fps,NativeLiveMode?"LIVE AVC":"VP9 NATIVE");c.text(text,720,794,25,0xffeef6ff,1140);drawNativeTimeline(c,overlay.sourceUs,betaDuration);
            c.icon("lb_ic_thumb_up",{810,834,24,24});c.text(NativeFeatures.likes.empty()?"Unavailable":NativeFeatures.likes,844,831,22,0xff9db4cc,230);c.icon("lb_ic_thumb_down",{1100,834,24,24});c.text(NativeFeatures.dislikes.empty()?"Unavailable":NativeFeatures.dislikes,1134,831,22,0xff9db4cc,230);c.text(NativeFeatures.subscribers,1410,831,22,0xff9db4cc,450);
            c.text(NativeFeatureStatus.empty()?"UP / DOWN Rows · CROSS Select":NativeFeatureStatus,60,831,22,0xff9db4cc,700);
            drawNativeTransport(c,overlay.paused,focus);if(clockUs()<sponsorNoticeUntil)c.text("SponsorBlock skipped segment",900,831,23,0xff46dd82,900);
            if(convert){nativeUiRows(linear,Width,0,118);nativeUiRows(linear,Width,780,Height);}
    }
    uint32_t* panelBackup(){constexpr size_t offset=16u*1024*1024;return mapped && tiledWords(Width,Height)*4<=offset && offset+size_t(Width)*Height*4<=Bytes/2?reinterpret_cast<uint32_t*>(static_cast<char*>(mapped)+offset):nullptr;}
    void restorePanelBackground(){if(panelSaved){auto* backup=panelBackup();if(backup)memcpy(linear,backup,size_t(Width)*Height*4);panelSaved=false;}}
    void drawBetaSidePanel(){if(!betaCanvas || !NativeSidePanel)return;auto* backup=panelBackup();if(!backup)return;if(!panelSaved){memcpy(backup,linear,size_t(Width)*Height*4);panelSaved=true;}auto& c=*betaCanvas;c.surface({linear,Width,Height,Width});c.rect(1240,0,680,1080,0xff080f18);c.text(NativeSidePanel==1?"Video information":"Technical stats",1275,40,35,0xffeef6ff,600);
        std::vector<std::string> lines;auto add=[&](const std::string& label,const std::string& value){lines.push_back(label+(value.empty()?"Unavailable":value));};
        if(NativeSidePanel==1){add("",betaVideo.title);add("Channel: ",betaVideo.channel);add("Views: ",betaVideo.views);add("Published: ",betaVideo.published);add("Likes: ",NativeFeatures.likes);add("Dislikes: ",NativeFeatures.dislikes);add("Subscribers: ",NativeFeatures.subscribers);lines.push_back("Description");std::string line;for(char ch:NativeVideoDescription){if(ch=='\n'){lines.push_back(line);line.clear();}else if(ch!='\r')line+=ch;if(line.size()>=62 && ch==' '){lines.push_back(line);line.clear();}if(lines.size()>=250)break;}if(!line.empty())lines.push_back(line);}
        else{add("Source: ",std::to_string(overlay.height)+"p / "+std::to_string(overlay.fps)+" fps");add("Decoder: ",NativeLiveMode?"H.264 software (live)":"Native VP9 service");lines.push_back("Output: 1920 x 1080 SDR");lines.push_back("Frames presented: "+std::to_string(pictures));lines.push_back("Convert average: "+std::to_string(pictures?convertUs/pictures:0)+" us");lines.push_back("Tile average: "+std::to_string(pictures?tileUs/pictures:0)+" us");lines.push_back("Flip wait average: "+std::to_string(pictures?waitUs/pictures:0)+" us");lines.push_back("Cadence gaps: "+std::to_string(cadenceGaps));lines.push_back("Audio buffered: "+std::to_string(NativeAudioBufferedMs)+" ms");lines.push_back("Audio underruns: "+std::to_string(NativeAudioUnderruns));lines.push_back("FPS fallback correction: "+std::string(NativeFpsCorrection?"On":"Off"));}
        unsigned top=std::min<unsigned>(NativePanelScroll,lines.size()>15?lines.size()-15:0);for(unsigned i=top;i<lines.size() && i<top+15;++i)c.text(lines[i],1275,120+int(i-top)*56,23,0xffc7d7e8,605,2);c.text("UP / DOWN Scroll · CIRCLE Close",1275,1015,23,0xff9db4cc,605);for(unsigned y=0;y<Height;++y)for(unsigned x=1240;x<Width;++x)linear[size_t(y)*Width+x]=nativeUiPixel(linear[size_t(y)*Width+x]);
    }
    void sponsorNotice(){sponsorNoticePending=true;}
    void markUiHold(){skipNextCadence=true;}
    int64_t playerPosition()const{return overlay.sourceUs;}
    int64_t playerDuration()const{return betaDuration;}
    unsigned playerResolution()const{return overlay.height;}
    bool playerPaused()const{return overlay.paused;}
    const std::string& playerVideoId()const{return betaVideo.id;}
    bool saveUiFrame(uint32_t* pixels,size_t words){if(!linear || !pixels || words<size_t(Width)*Height)return false;memcpy(pixels,linear,size_t(Width)*Height*4);return true;}
    bool restoreUiFrame(const uint32_t* pixels,size_t words){if(!linear || !pixels || words<size_t(Width)*Height)return false;memcpy(linear,pixels,size_t(Width)*Height*4);return true;}
    bool showTransportMenu(int focus){if(!betaCanvas || !linear)return false;betaTransportFocus=focus;overlay.show(clockUs(),overlay.paused);restorePanelBackground();drawBetaPlayerUi(focus);drawBetaSidePanel();unsigned index=serial%2;if(parallelPresentation)tiler.frame(linear,static_cast<uint32_t*>(buffers[index].data),Width,Height);else tileFrameFast(linear,static_cast<uint32_t*>(buffers[index].data),Width,Height);return flip(index);}
    bool showSeekPreview(int64_t position,const smarttube::Image* image,const std::string& status,unsigned previewSeconds){if(!betaCanvas || !linear)return false;drawBetaPlayerUi(position>=overlay.sourceUs?2:0,false);drawNativeSeekView(*betaCanvas,betaVideo,position,betaDuration,image,status,previewSeconds);nativeUiRows(linear,Width,0,118);nativeUiRows(linear,Width,780,Height);for(unsigned y=568;y<776;++y)for(unsigned x=796;x<1124;++x)linear[size_t(y)*Width+x]=nativeUiPixel(linear[size_t(y)*Width+x]);unsigned index=serial%2;if(parallelPresentation)tiler.frame(linear,static_cast<uint32_t*>(buffers[index].data),Width,Height);else tileFrameFast(linear,static_cast<uint32_t*>(buffers[index].data),Width,Height);return flip(index);}
    bool showQualityMenu(unsigned selected){if(!betaCanvas || !linear)return false;betaCanvas->surface({linear,Width,Height,Width});drawNativeQualityView(*betaCanvas,selected);for(unsigned y=0;y<Height;++y)for(unsigned x=1260;x<Width;++x)linear[size_t(y)*Width+x]=nativeUiPixel(linear[size_t(y)*Width+x]);unsigned index=serial%2;if(parallelPresentation)tiler.frame(linear,static_cast<uint32_t*>(buffers[index].data),Width,Height);else tileFrameFast(linear,static_cast<uint32_t*>(buffers[index].data),Width,Height);return flip(index);}
    void bindBetaUi(smarttube::Canvas* canvas){betaCanvas=canvas;}
    void setBetaVideo(const smarttube::Video& video){betaVideo=video;sponsorNoticePending=false;sponsorNoticeUntil=0;}
    void updateBetaVideo(const smarttube::Video& video){if(!video.title.empty())betaVideo.title=video.title;if(!video.channel.empty())betaVideo.channel=video.channel;if(!video.views.empty())betaVideo.views=video.views;if(!video.published.empty())betaVideo.published=video.published;NativeFeatures.apply(betaVideo);}
    void setLiveVideo(bool enabled){NativeLiveMode=enabled;}
    void setBetaDuration(int64_t duration){betaDuration=duration;}
    bool beginBetaUi(smarttube::Canvas& canvas){if(!linear)return false;canvas.surface({linear,Width,Height,Width});return true;}
    bool finishBetaUi(){nativeUiRows(linear,Width,0,Height);unsigned index=serial%2;if(parallelPresentation)tiler.frame(linear,static_cast<uint32_t*>(buffers[index].data),Width,Height);else tileFrameFast(linear,static_cast<uint32_t*>(buffers[index].data),Width,Height);return flip(index);}
#endif
    bool completionBanner(){if(!linear)return false;overlay.enabled=false;for(size_t i=0;i<size_t(Width)*Height;++i)linear[i]=0xff000000;PlayerOverlay::text(linear,180,400,"VIDEO COMPLETE",5,Width,Height);PlayerOverlay::text(linear,180,510,"PLAY OR RESUME STARTS AGAIN FROM BEGINNING",3,Width,Height);unsigned index=serial%2;if(parallelPresentation)tiler.frame(linear,static_cast<uint32_t*>(buffers[index].data),Width,Height);else tileFrameFast(linear,static_cast<uint32_t*>(buffers[index].data),Width,Height);return flip(index);}
    bool replayBanner(unsigned capture,unsigned pipeline){if(!linear)return false;overlay.enabled=false;for(size_t i=0;i<size_t(Width)*Height;++i)linear[i]=0xff000000;char label[80];snprintf(label,sizeof(label),"LOCAL CAPTURE %u   PIPELINE %u",capture,pipeline);PlayerOverlay::text(linear,180,350,label,5,Width,Height);PlayerOverlay::text(linear,180,470,"SAME VIDEO BYTES   NO NETWORK   NO AUDIO",3,Width,Height);PlayerOverlay::text(linear,180,550,"CIRCLE STOPS REPLAY TESTS",3,Width,Height);unsigned index=serial%2;if(parallelPresentation)tiler.frame(linear,static_cast<uint32_t*>(buffers[index].data),Width,Height);else tileFrameFast(linear,static_cast<uint32_t*>(buffers[index].data),Width,Height);return flip(index);}
    bool catalogMenu(const std::vector<smarttube::Video>& videos,unsigned selected,bool loading,bool failed,unsigned category=0){if(!linear)return false;overlay.enabled=false;drawNativeCatalog(linear,videos,selected,loading,failed,category);unsigned index=serial%2;if(parallelPresentation)tiler.frame(linear,static_cast<uint32_t*>(buffers[index].data),Width,Height);else tileFrameFast(linear,static_cast<uint32_t*>(buffers[index].data),Width,Height);return flip(index);}
    void setFilteredScaling(bool enabled){filteredScaling=enabled;log("presentation_scaler bilinear=%d",enabled);}
    void setMotionReference(bool enabled,bool plain){referenceOverlay=enabled;referencePlain=plain;log("presentation_motion_reference enabled=%d plain=%d per_frame_pixels=8",enabled,plain);}
    void setPrepareBeforeDeadline(bool enabled){prepareBeforeDeadline=enabled;log("presentation_prepare_early enabled=%d",enabled);}
    void setParallelPresentation(bool enabled){parallelPresentation=enabled;log("presentation_mode parallel_conversion=%d parallel_tiling=%d",enabled,enabled);}
    uint64_t pictures=0,convertUs=0,tileUs=0,waitUs=0,firstFlip=0,lastFlip=0,maxInterval=0,lateIntervals=0;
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
        if(!checked("allocate",sceKernelAllocateMainDirectMemory(Bytes,0x20000,3,&physical))) return false;allocated=true;
        if(!checked("map",sceKernelMapDirectMemory(&mapped,Bytes,0x33,0,physical,0x20000))) return false;
        if(tiledWords(Width,Height)*4>Bytes/2 || PS5_TilePixel(Width-1,Height-1,Width)>=Bytes/8) return false;
        memset(mapped,0,Bytes);buffers[0].data=mapped;buffers[1].data=static_cast<char*>(mapped)+Bytes/2;
        if(!checked("queue",sceKernelCreateEqueue(&events,"PStube native presentation"))) return false;
        if(!checked("event",sceVideoOutAddFlipEvent(events,handle,nullptr))) return false;eventAdded=true;
        if(!checked("rate",sceVideoOutSetFlipRate(handle,0))) return false;
        PS5_VideoAttr attr{};sceVideoOutSetBufferAttribute2(&attr,0x8000000022000000ULL,0,Width,Height,0,0,0);
        if(!checked("buffers",sceVideoOutRegisterBuffers2(handle,0,0,buffers,2,&attr,0,nullptr))) return false;
        linear=static_cast<uint32_t*>(malloc(size_t(Width)*Height*4));
        log("present_ready=%d output=1920x1080 color_conversion=cpu scaler=nearest bt709_limited=1",linear!=nullptr);
        if(linear)log("present_parallel_tiling worker_started=%d worker_stack_bytes=262144 serial_fallback=1",tiler.start(256*1024));
        if(linear)log("present_parallel_conversion worker_started=%d worker_stack_bytes=262144 serial_fallback=1",conversion.start());
        if(linear) checked("hide_splash",sceSystemServiceHideSplashScreen());
        return linear!=nullptr;
    }
    void resetMetrics(){cadenceGaps=0;skipNextCadence=false;pictures=convertUs=tileUs=waitUs=firstFlip=lastFlip=maxInterval=lateIntervals=0;
        paceWaitUs=maxLateUs=confirmedFlips=eventEarly=0;minInterval=UINT64_MAX;shortIntervals=0;traceCount=0;maxSubmitLateUs=submitLateOver2ms=0;pacing.reset();}
    void setTarget(uint64_t deadline){externalTarget=deadline;haveExternalTarget=true;}
    bool frame(const SceVideodec2OutputInfo& out) {
        if(!linear || out.frame_format!=0 || (out.pitch_bytes && out.pitch_bytes!=out.pitch)) return false;
#ifdef PSTUBE_NATIVE_AUDIO
        if(!pictures && !audio.start()) return false;
#endif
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

        bool convertedOk=parallelPresentation?conversion.frame(static_cast<const uint8_t*>(out.buffer),out.buffer_size,out.width,out.height,out.pitch,linear,size_t(Width)*Height,Width,Height,filteredScaling):(filteredScaling?previewNv12Filtered:previewNv12)(static_cast<const uint8_t*>(out.buffer),out.buffer_size,out.width,out.height,out.pitch,linear,size_t(Width)*Height,Width,Height,0,0);
        if(!convertedOk)return false;
        if(referenceOverlay && !drawMotionReference(linear,size_t(Width)*Height,Width,Height,pictures,referencePlain))return false;
#ifdef PSTUBE_NATIVE_AUDIO
        if(referenceOverlay && syncFlashFrame(pictures)) for(unsigned y=32;y<160;++y) for(unsigned x=32;x<160;++x) linear[size_t(y)*Width+x]=0xffffffff;
#endif
#ifdef PSTUBE_NATIVE_BETA_UI
        panelSaved=false;
        if(sponsorNoticePending){sponsorNoticeUntil=clockUs()+3000000;overlay.show(clockUs(),overlay.paused);sponsorNoticePending=false;}
        if(betaCanvas && overlay.visible(clockUs())){
            drawBetaPlayerUi();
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
        uint64_t converted=clockUs();unsigned index=serial%2;
        if(parallelPresentation)tiler.frame(linear,static_cast<uint32_t*>(buffers[index].data),Width,Height);else tileFrameFast(linear,static_cast<uint32_t*>(buffers[index].data),Width,Height);
        uint64_t tiled=clockUs();
        if(prepareBeforeDeadline && !waitForTarget())return false;
        uint64_t submitBegin=clockUs(),submitLate=submitBegin>target?submitBegin-target:0;
        if(submitLate>maxSubmitLateUs)maxSubmitLateUs=submitLate;if(submitLate>2000)++submitLateOver2ms;
        if(!flip(index))return false;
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
        log("presentation_result input=%ux%u output=1920x1080 pictures=%llu convert_us=%llu tile_us=%llu flip_wait_us=%llu displayed_span_us=%llu max_interval_us=%llu intervals_over_25ms=%llu cpu_conversion=1 audio=%u pacing_fps=%u pace_wait_us=%llu max_late_us=%llu confirmed_flips=%llu early_events=%llu",
            width,height,(unsigned long long)pictures,(unsigned long long)convertUs,(unsigned long long)tileUs,
            (unsigned long long)waitUs,(unsigned long long)(lastFlip-firstFlip),(unsigned long long)maxInterval,(unsigned long long)lateIntervals,
#if defined(PSTUBE_NATIVE_AUDIO) || defined(PSTUBE_NATIVE_MEDIA)
            1u,
#else
            0u,
#endif
            sourceFps,(unsigned long long)paceWaitUs,(unsigned long long)maxLateUs,(unsigned long long)confirmedFlips,(unsigned long long)eventEarly);
    }
    void close() {
        conversion.close();tiler.close();
        if(eventAdded) {checked("remove_event",sceVideoOutDeleteFlipEvent(events,handle));eventAdded=false;}
        if(handle>=0) {sceVideoOutClose(handle);handle=-1;}
        if(events) {checked("delete_queue",sceKernelDeleteEqueue(events));events=nullptr;}
        if(mapped) {checked("unmap",sceKernelMunmap(mapped,Bytes));mapped=nullptr;}
        if(allocated) {checked("release",sceKernelReleaseDirectMemory(physical,Bytes));allocated=false;}
        free(linear);linear=nullptr;
    }
};
}
