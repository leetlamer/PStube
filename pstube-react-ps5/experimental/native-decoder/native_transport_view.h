#pragma once
#include "../../src/shared/app_ui.h"
#include "../../src/seek_timeline.h"
#include "native_service_state.h"
#include "native_transport_layout.h"
#include "native_chapter_row.h"
#include "video_formats.h"
namespace pstube_native {
inline void drawNativeSponsorMarkers(smarttube::Canvas& canvas,int64_t duration,int y=900){if(duration<=0 || !NativeSponsorEnabled)return;const uint32_t colors[]={0xff00d400,0xffffff00,0xff00ffff,0xff0202ed,0xffcc00ff};for(auto range:NativeSponsorMarkers){int a=60+int(std::clamp(range.start*1000000/duration,0.0,1.0)*1800),b=60+int(std::clamp(range.end*1000000/duration,0.0,1.0)*1800);if(b>a)canvas.rect(a,y,b-a,8,colors[std::min(4u,range.category)]);}}
inline void drawNativeTransport(smarttube::Canvas& canvas,bool paused,int focus=-1){
    const char* icons[]={"lb_ic_skip_previous",paused?"lb_ic_play":"lb_ic_pause","lb_ic_skip_next","icon_settings","action_screen_off","lb_ic_thumb_up","lb_ic_thumb_down","action_channel","lb_ic_cc","action_playlist_add","action_subscribe","action_info","action_video_stats","lb_ic_skip_next","action_chat","icon_settings"};
    const std::string labels[]={"Previous Video",paused?"Resume":"Pause","Next Video","Formats","Close video",NativeFeatures.reaction==1?"Liked":"Like",NativeFeatures.reaction==-1?"Disliked":"Dislike","Channel",NativeCaptionIndex>=0?"CC On":"CC","Playlist",NativeFeatures.subscribed?"Subscribed":"Subscribe","Information","Stats",NativeEndMode==1?"Loop":NativeEndMode==2?"Stop at end":"Play next","Comments",NativeHdrEnabled?"HDR On":"HDR Off"};
    for(int i=0;i<16;++i){bool secondary=nativeTransportSecondary(i);int column=nativeTransportColumn(i);int x=60+column*225,y=secondary?992:914,w=209;
        canvas.roundedRect({x,y,w,60},13,i==focus?0xff216fb3:0xff162332);
        if(i==7 && NativeChannelImage)canvas.roundedImage(*NativeChannelImage,{x+12,y+10,40,40},20,i==focus?0xff216fb3:0xff162332);else canvas.icon(icons[i],{x+14,y+12,36,36});
        canvas.text(labels[i],x+64,y+16,i==0?20:22,0xffeef6ff,w-72);
    }
}
inline void drawNativeTimeline(smarttube::Canvas& canvas,int64_t position,int64_t duration,bool seeking=false,const NativeChapterRow* chapters=nullptr,int64_t chapterPosition=-1){
    int marker=60+nativeTimelineWidth(position,duration);
    canvas.rect(60,788,650,40,0xff080f18);canvas.text(probe::playbackTime(double(std::max<int64_t>(0,position))/1000000)+" / "+probe::playbackTime(double(std::max<int64_t>(0,duration))/1000000),60,794,25,0xffeef6ff,650);
    canvas.rect(50,856,1820,36,0xff080f18);canvas.roundedRect({60,870,1800,8},4,0xff33475d);int buffered=nativeTimelineWidth(NativeBufferedVideoUs.load(std::memory_order_relaxed),duration);if(buffered>marker-60)canvas.rect(marker,870,buffered-(marker-60),8,NativeBufferColor);canvas.roundedRect({60,870,std::max(0,marker-60),8},4,0xffe53935);drawNativeSponsorMarkers(canvas,duration,870);if(duration>0)for(const auto& chapter:NativeFeatures.chapters){if(chapter.startUs<=0 || chapter.startUs>=duration)continue;int gap=60+int(chapter.startUs*1800/duration);canvas.rect(gap-2,869,4,10,0xff080f18);}
    if(chapters)chapters->draw(canvas,chapterPosition>=0?chapterPosition:position);
    if(seeking)canvas.roundedRect({marker-7,860,14,28},7,0xffeef6ff);
}
inline void drawNativeSeekView(smarttube::Canvas& canvas,const smarttube::Video&,int64_t position,int64_t duration,const smarttube::Image* preview,const std::string& status,unsigned previewSeconds){
    // The same timeline and transport remain visible; preview is a single overlay.
    constexpr int x=800,y=572;canvas.rect(x-4,y-4,328,208,0xff080f18);canvas.roundedRect({x-3,y-3,326,186},14,0xff329dff);
    if(preview)canvas.roundedImage(*preview,{x,y,320,180},12,0xff080f18);else{canvas.roundedRect({x,y,320,180},12,0xff172635);canvas.text(status,x+16,y+60,20,0xff9db4cc,290,2);}
    canvas.text(preview?"Preview ~"+probe::playbackTime(previewSeconds):"Seeking...",x+8,y+181,18,0xff9db4cc,304);
    NativeChapterRow chapters;
    chapters.prepare(canvas,NativeFeatures.chapters);
    drawNativeTimeline(canvas,position,duration,true,&chapters);
}
inline void drawNativeQualityView(smarttube::Canvas& canvas,unsigned selected){
    canvas.rect(1260,0,660,1080,0xff080f18);
    canvas.text("Video formats",1300,52,38,0xffeef6ff,580);
    const auto& playing=NativeFormats.playing;
    if(!playing.automatic())canvas.text(std::string(NativeFormats.playingFallback()?"Fallback  ":"Playing  ")+playing.label(),1300,116,23,0xffa6d8ff,590);
    if(!NativeFormats.rows.empty()){
        const auto& top=NativeFormats.rows.front();
        std::string highest="Highest listed  "+std::to_string(top.edge())+(top.edge()==2160?"p (4K)":"p");
        if(top==NativeFormats.verification)highest+=" · "+std::string(NativeFormats.verificationLabel());
        else if(NativeFormats.segmentRefused(top))highest+=" · HTTP 403";
        canvas.text(highest,1300,148,19,0xffc8d9e8,590);
    }
    const unsigned count=unsigned(NativeFormats.rows.size())+1,visible=9;
    unsigned first=std::min(selected>4?selected-4:0u,count>visible?count-visible:0u);
    for(unsigned i=first;i<std::min(count,first+visible);++i){
        const VideoFormat row=i?NativeFormats.rows[i-1]:VideoFormat{};
        const int y=176+int(i-first)*82;
        canvas.roundedRect({1290,y,600,74},12,i==selected?0xff216fb3:0xff162332);
        canvas.text(row.label(),1310,y+7,25,0xffeef6ff,565);
        std::string detail=row.sourceDescription();
        if(i && row==NativeFormats.verification)detail=std::string(NativeFormats.verificationLabel())+" · "+row.sourceDescription();
        else if(i && NativeFormats.segmentRefused(row))detail="Video segment refused (HTTP 403)";
        else if(i && row==playing)detail+=" · Playing";
        if(row==NativeFormats.choice)detail+=" · Selected";
        canvas.text(detail,1310,y+42,19,0xffc8d9e8,565);
    }
        canvas.text(NativeFormats.notice,1300,938,21,0xffffcb80,575,2);
        canvas.text("Up / Down   ·   Cross select   ·   Circle back",1300,1010,21,0xff9db4cc,590);
}

}
