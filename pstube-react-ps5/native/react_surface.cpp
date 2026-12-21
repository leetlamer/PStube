#include "react_surface.h"
#include "react_bundle.h"
#include "../src/card_progress.h"
#include "react_heap.h"
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace pstube_react {
using smarttube::BrowseView;
using smarttube::Canvas;
using smarttube::Rect;
using smarttube::Video;

struct Draw {
    int op, x, y, w, h, value, index;
    uint32_t color;
    std::string label;
};
struct SurfaceState {
    JSRuntime* runtime=nullptr;
    JSContext* context=nullptr;
    JSValue render=JS_UNDEFINED;
    Log log=nullptr;
    std::vector<int> layout, nextLayout;
    std::vector<std::string> options;
    std::vector<Draw> commands;
    bool enabled=false;
};
static SurfaceState state;
static ReactHeap uiHeap;

static int integer(JSContext* ctx,JSValueConst array,unsigned index) {
    JSValue value=JS_GetPropertyUint32(ctx,array,index);
    int32_t result=0;JS_ToInt32(ctx,&result,value);JS_FreeValue(ctx,value);
    return result;
}
static unsigned length(JSContext* ctx,JSValueConst array) {
    JSValue value=JS_GetPropertyStr(ctx,array,"length");uint32_t result=0;
    JS_ToUint32(ctx,&result,value);JS_FreeValue(ctx,value);return result;
}

static JSValue commit(JSContext* ctx,JSValueConst,int argc,JSValueConst* argv) {
    if(argc!=1 || JS_IsArray(ctx,argv[0])!=1)return JS_ThrowTypeError(ctx,"invalid scene");
    unsigned n=length(ctx,argv[0]);
    if(n>1500)return JS_ThrowRangeError(ctx,"scene exceeds viewport budget");
    std::vector<Draw> next;next.reserve(n);
    for(unsigned i=0;i<n;++i){
        JSValue row=JS_GetPropertyUint32(ctx,argv[0],i);
        Draw d{integer(ctx,row,0),integer(ctx,row,1),integer(ctx,row,2),integer(ctx,row,3),
               integer(ctx,row,4),integer(ctx,row,5),integer(ctx,row,6),uint32_t(integer(ctx,row,7)),{}};
        JSValue val=JS_GetPropertyUint32(ctx,row,9);
        const char* text=JS_ToCString(ctx,val);
        if(text){d.label=text;JS_FreeCString(ctx,text);}
        JS_FreeValue(ctx,val);JS_FreeValue(ctx,row);next.push_back(std::move(d));
    }
    state.commands.swap(next);
    return JS_UNDEFINED;
}
static void reportException(const char* stage) {
    JSValue error=JS_GetException(state.context);
    const char* message=JS_ToCString(state.context,error);
    if(state.log)state.log("react_ui_error stage=%s message=%.240s",stage,message?message:"unknown");
    if(message)JS_FreeCString(state.context,message);
    JS_FreeValue(state.context,error);
}
bool initialize(Log log) {
    state.log=log;state.runtime=uiHeap.start();
    if(!state.runtime)return false;
    JS_SetMemoryLimit(state.runtime,32u*1024*1024);
    JS_SetGCThreshold(state.runtime, 2u*1024*1024);
    JS_SetMaxStackSize(state.runtime,512u*1024);
    state.context=JS_NewContext(state.runtime);if(!state.context)return false;
    auto* ctx=state.context;
    JSValue global=JS_GetGlobalObject(ctx);
    JS_SetPropertyStr(ctx,global,"commitPStubeScene",JS_NewCFunction(ctx,commit,"commitPStubeScene",1));
    JSValue result=JS_Eval(ctx,ReactBundle,sizeof(ReactBundle)-1,"pstube-ui.js",JS_EVAL_TYPE_GLOBAL);
    if(JS_IsException(result))reportException("bundle");
    else {state.render=JS_GetPropertyStr(ctx,global,"renderPStube");state.enabled=JS_IsFunction(ctx,state.render);}
    JS_FreeValue(ctx,result);JS_FreeValue(ctx,global);
    if(log)log("react_ui_start ok=%d bundle_bytes=%zu",state.enabled,sizeof(ReactBundle)-1);
    return state.enabled;
}
void shutdown(){
    if(state.log && state.runtime)state.log("react_ui_shutdown heap_peak=%zu",uiHeap.highWater());
    if(state.context){JS_FreeValue(state.context,state.render);JS_FreeContext(state.context);}
    if(state.runtime)JS_FreeRuntime(state.runtime);
    state=SurfaceState{};
}
static size_t clampOffset(double v,size_t max){
    return std::min(max,size_t(std::max(0.0,std::floor(v))));
}
static void property(JSContext* ctx,JSValueConst obj,const char* key,int n){
    JS_SetPropertyStr(ctx,obj,key,JS_NewInt32(ctx,n));
}
static bool update(const BrowseView& v,int group,int setting,const std::vector<std::string>& options,const smarttube::Keyboard* keyboard){
    // Only geometry crosses into JS. Native textures, account tokens, metadata and playback clocks stay native.
    auto pixel=[](double v){return int(std::lround(std::max(0.0,v)*1024.0));};
    const int expand=pixel(v.sidebarExpansion<0?(v.sidebar?1:0):v.sidebarExpansion);
    const int vertical=pixel(v.verticalOffset),channel=pixel(v.channelOffset);
    auto& key=state.nextLayout;key.clear();
    key.insert(key.end(),{expand,vertical,channel,int(v.videos.size()),int(v.selected),v.menu,int(v.sidebar),
        int(v.shorts),int(v.channelList),int(v.channelRail.size()),int(v.channelCursor),int(v.channelFocus),
        int(v.contentHidden),group,setting,int(v.menuItems.size()),int(v.shelves.size())});
    key.push_back(keyboard!=nullptr);
    if(keyboard)key.insert(key.end(),{keyboard->historyIndex,int(keyboard->recent.size()),pixel(keyboard->sheetProgress)});
    key.insert(key.end(),v.menuItems.begin(),v.menuItems.end());
    // Only four neighboring shelf offsets can affect the visible scene.
    const size_t focus=clampOffset(vertical/1024.0,v.shelves.size());
    const size_t first=focus?focus-1:0;
    const size_t end=std::min(v.shelves.size(),first+4);
    for(size_t i=first;i<end;++i){
        key.insert(key.end(),{int(v.shelves[i].first),int(v.shelves[i].count),int(v.shelves[i].portrait),pixel(i<v.shelfOffsets.size()?v.shelfOffsets[i]:0)});
    }
    if(key==state.layout&&options==state.options)return true;
    auto* ctx=state.context;JSValue m=JS_NewObject(ctx);
    property(ctx,m,"count",int(v.videos.size()));property(ctx,m,"selected",int(v.selected));
    property(ctx,m,"keyboard",keyboard!=nullptr);
    if(keyboard){
        property(ctx,m,"historyIndex",keyboard->historyIndex);
        property(ctx,m,"historyCount",int(keyboard->recent.size()));
        property(ctx,m,"historyRows",keyboard->historyRows);
        property(ctx,m,"historyFirst",keyboard->firstRecent());
        JS_SetPropertyStr(ctx,m,"sheet",JS_NewFloat64(ctx,keyboard->sheetProgress));
    }
    property(ctx,m,"menu",v.menu);property(ctx,m,"sidebar",v.sidebar);property(ctx,m,"shorts",v.shorts);
    property(ctx,m,"channelList",v.channelList);property(ctx,m,"channelCount",int(v.channelRail.size()));
    property(ctx,m,"channelCursor",int(v.channelCursor));property(ctx,m,"channelFocus",v.channelFocus);
    property(ctx,m,"settings",v.contentHidden);property(ctx,m,"group",group);property(ctx,m,"setting",setting);
    JS_SetPropertyStr(ctx,m,"expand",JS_NewFloat64(ctx,expand/1024.0));
    JS_SetPropertyStr(ctx,m,"vertical",JS_NewFloat64(ctx,vertical/1024.0));
    JS_SetPropertyStr(ctx,m,"channelOffset",JS_NewFloat64(ctx,channel/1024.0));
    JSValue menu=JS_NewArray(ctx);unsigned n=0;
    for(auto id:v.menuItems)JS_SetPropertyUint32(ctx,menu,n++,JS_NewInt32(ctx,id));
    JS_SetPropertyStr(ctx,m,"menuItems",menu);
    JSValue shelves=JS_NewArray(ctx);JS_SetPropertyStr(ctx,shelves,"length",JS_NewUint32(ctx,v.shelves.size()));
    for(size_t i=first;i<end;++i){
        JSValue tuple=JS_NewArray(ctx);
        JS_SetPropertyUint32(ctx,tuple,0,JS_NewUint32(ctx,v.shelves[i].first));
        JS_SetPropertyUint32(ctx,tuple,1,JS_NewUint32(ctx,v.shelves[i].count));
        JS_SetPropertyUint32(ctx,tuple,2,JS_NewFloat64(ctx,i<v.shelfOffsets.size()?v.shelfOffsets[i]:0));
        JS_SetPropertyUint32(ctx,tuple,3,JS_NewBool(ctx,v.shelves[i].portrait));
        JS_SetPropertyUint32(ctx,shelves,i,tuple);
    }
    JS_SetPropertyStr(ctx,m,"shelves",shelves);
    JSValue rows=JS_NewArray(ctx);n=0;
    for(const auto& row:options)JS_SetPropertyUint32(ctx,rows,n++,JS_NewStringLen(ctx,row.data(),row.size()));
    JS_SetPropertyStr(ctx,m,"options",rows);
    JSValue result=JS_Call(ctx,state.render,JS_UNDEFINED,1,&m);JS_FreeValue(ctx,m);
    bool ok=!JS_IsException(result);
    if(!ok)reportException("render");
    JS_FreeValue(ctx,result);
    if(ok){
        JSContext* jobContext=nullptr;
        for(int i=0;i<32;++i){
            int job=JS_ExecutePendingJob(state.runtime,&jobContext);
            if(job<0){reportException("job");return false;}
            if(!job)break;
        }
        state.layout.swap(key);state.options=options;
    }
    return ok;
}
static const Video* at(const std::vector<Video>& videos,int i){
    return i>=0 && size_t(i)<videos.size()?&videos[i]:nullptr;
}
static void text(Canvas& c,const BrowseView& v,const Draw& d,const smarttube::Keyboard* keyboard){
    const auto& label=d.label;
    const Video* item=at(v.videos,d.index);
    std::string value;
    if(label.empty() || label[0]!='@')value=label;
    else if(label=="@title" || label=="@focusedTitle"){if(item)value=item->title;}
    else if(label=="@byline" && item){value=item->channel;if(!item->subscribers.empty())value+=(value.empty()?"":"  ·  ")+item->subscribers;}
    else if(label=="@publication" && item){value=item->views;if(!item->published.empty())value+=(value.empty()?"":"  ·  ")+item->published;}
    else if(label=="@ratings" && item){
        if(!item->likes.empty())value=item->likes+" likes";
        if(!item->dislikes.empty())value+=(value.empty()?"":"  ·  ")+item->dislikes+" dislikes";}
    else if(label=="@query" && keyboard){
        smarttube::drawSearchQuery(c,*keyboard,{d.x,d.y,d.w,d.value},d.value,d.color);
        return;
    }else if(label=="@recentSearch" && keyboard && d.index>=0 && size_t(d.index)<keyboard->recent.size())
        value=keyboard->recent[d.index];
    else if(label=="@shelf" && d.index>=0 && size_t(d.index)<v.shelves.size())value=v.shelves[d.index].title;
    else if(label=="@heading")value=v.heading;
    else if(label=="@settingsSub")value="PStube preferences";
    else if(label=="@sectionInfo")value=v.busy?"Loading…":v.videos.empty()?"":std::to_string(v.selected+1)+" of "+std::to_string(v.videos.size());
    else if(label=="@channelRail"){if(auto* entry=at(v.channelRail,d.index))value=entry->title;}
    else if(label=="@version"){
        c.centeredBoldText(v.buildLabel,{d.x,d.y,d.w,d.value},d.value,d.color);
        return;
    }
    else if(label=="@menu" && d.index>=0 && d.index<smarttube::MenuCount)value=smarttube::menuLabel(d.index);
    else if(label=="@account")value=v.linked?(v.accountName.empty()?"Account":v.accountName):"Sign in";
    else if(label=="@empty")value=v.busy?"Loading videos…":"No videos here yet";
    else if(label=="@detail"){
        if(!v.toast.empty())value=v.toast;
        else if(v.contentHidden)value="D-pad to choose   ·   Cross to open   ·   Circle to return";
        else if(!v.sidebar && v.selected<v.videos.size()){
            const auto& selected=v.videos[v.selected];value=selected.title;
            if(!selected.published.empty())value+="   ·   "+selected.published;
        }
        else value=v.status;
    }else if(label=="@summary"){
        if(v.contentHidden)return;
        if(!v.status.empty())value=v.status;
        else if(!v.sidebar && !v.description.empty())value=v.description;
        else if(!v.sidebar && v.selected<v.videos.size()){
            const auto& selected=v.videos[v.selected];value=selected.channel;
            for(const auto& detail:{selected.subscribers,selected.views,
                    selected.likes.empty()?std::string{}:selected.likes+" likes",
                    selected.dislikes.empty()?std::string{}:selected.dislikes+" dislikes"})
                if(!detail.empty())value+=(value.empty()?"":"   ·   ")+detail;
            if(value.empty())value=v.controlHint;
        }
        else value=v.controlHint;
    }
    if(label=="@focusedTitle" || label=="@summary")c.marquee(value,d.x,d.y,d.value,d.color,d.w,v.selectedSeconds);
    else c.text(value,d.x,d.y,d.value,d.color,d.w);
}
static void thumb(Canvas& c,const BrowseView& v,const Draw& d){
    const Video* item=at(v.videos,d.index);if(!item)return;
    const Rect r{d.x,d.y,d.w,d.h};auto found=v.thumbnails.find(item->id);
    if(found!=v.thumbnails.end() && found->second)c.roundImageTop(*found->second,r,d.value,d.color);
    else{c.roundedRect(r,d.value,0xff253548);c.playIcon(d.x+d.w/2-14,d.y+d.h/2-14,28,0xff71859a);}
    if(unsigned p=smarttube::cardProgressPercent(*item,v.library)){
        c.rect(d.x+3,d.y+d.h-5,d.w-6,4,0xff4b5564);
        c.rect(d.x+3,d.y+d.h-5,int((d.w-6)*p/100),4,0xffec4357);
    }
    if(item->badge.empty())return;
    bool live=item->badge=="LIVE"||item->badge=="Live"||item->badge=="LIVE NOW";
    int w=live?70:std::clamp(int(item->badge.size())*12+18,55,std::max(55,d.w-14));
    Rect badge{d.x+d.w-w-10,d.y+d.h-40,w,28};
    c.roundedRect(badge,7,live?0xffa92135:0xff101824);
    c.centeredBoldText(live?"LIVE":item->badge,badge,17,0xffffffff);
}
bool browse(Canvas& c,const BrowseView& v,int group,int setting,const std::vector<std::string>& options,const smarttube::Keyboard* keyboard){
    if(!state.enabled)return false;
    if(!update(v,group,setting,options,keyboard)){
        if(state.log)state.log("react_ui_fallback heap_peak=%zu",uiHeap.highWater());
        shutdown();return false;
    }
    c.origin(0);c.clip({0,0,1920,1080});
    for(const auto& d:state.commands){
        Rect r{d.x,d.y,d.w,d.h};
        switch(d.op){
        case 1: if(d.value)c.roundedRect(r,d.value,d.color);else c.rect(d.x,d.y,d.w,d.h,d.color);break;
        case 2: text(c,v,d,keyboard);break;
        case 3: c.icon(d.label,r,d.color);break;
        case 4: c.clip(r);break;
        case 5: thumb(c,v,d);break;
        case 6: if(v.linked&&v.accountImage)c.roundedImage(*v.accountImage,r,d.value,0xff172231);
                else {c.roundedRect(r,d.value,0xff304b64);c.icon("icon_channels",{d.x+10,d.y+10,d.w-20,d.h-20});}break;
        case 9: smarttube::drawMenuClock(c,r);break;
        case 8: if(keyboard)smarttube::drawSearchKeys(c,*keyboard,d.y);break;
        case 7:{auto* item=at(d.value?v.channelRail:v.videos,d.index);if(!item)break;
                auto it=v.thumbnails.find(item->id);
                if(it!=v.thumbnails.end()&&it->second)c.roundedImage(*it->second,r,d.w/2,0xff172231);
                else c.icon("icon_channels",r,0xff97afc4);break;}
        }
    }
    c.clip({0,0,1920,1080});return true;
}
}
