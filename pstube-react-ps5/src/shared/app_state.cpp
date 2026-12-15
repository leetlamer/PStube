#include "app_storage.h"
#include "app_state.h"
#include <algorithm>
#include <stdio.h>
namespace smarttube {
namespace {
bool valid(const Video& v) {return !v.id.empty() && v.id.size()<=64 && v.title.size()<=1024 && v.channel.size()<=512 && v.thumbnail.size()<=2048 && v.badge.size()<=32 && v.views.size()<=512 && v.published.size()<=256 && v.likes.size()<=128 && v.dislikes.size()<=128 && v.subscribers.size()<=256 && v.resumeMs<=43200000;}
std::string videoJson(const Video& v) {return "{\"id\":"+quoteJson(v.id)+",\"title\":"+quoteJson(v.title)+",\"channel\":"+quoteJson(v.channel)+",\"thumbnail\":"+quoteJson(v.thumbnail)+",\"badge\":"+quoteJson(v.badge)+",\"views\":"+quoteJson(v.views)+",\"published\":"+quoteJson(v.published)+",\"likes\":"+quoteJson(v.likes)+",\"dislikes\":"+quoteJson(v.dislikes)+",\"subscribers\":"+quoteJson(v.subscribers)+",\"resumeMs\":"+std::to_string(v.resumeMs)+"}";}
void readList(const Json* node,std::vector<Video>& out) {
    if(!node || node->type!=Json::Array) return;
    for(const auto& item:node->children) {
        Video v{item.string("id"),item.string("title"),item.string("channel"),item.string("thumbnail")};
        v.views=item.string("views");v.published=item.string("published");v.likes=item.string("likes");v.dislikes=item.string("dislikes");v.subscribers=item.string("subscribers");v.badge=item.string("badge");const auto position=item.integer("resumeMs");if(position>0 && position<=43200000) v.resumeMs=(unsigned)position;
        if(valid(v) && out.size()<40) out.push_back(v);
    }
}
void prepend(std::vector<Video>& out,const Video& video) {
    if(!valid(video)) return;
    out.erase(std::remove_if(out.begin(),out.end(),[&](const Video& v){return v.id==video.id;}),out.end());
    out.insert(out.begin(),video);if(out.size()>40) out.resize(40);
}
}
void PlaybackQuality::begin(const Preferences& preferences,int overrideHeight) {
    height=qualityIndex(overrideHeight)>=0?overrideHeight:defaultQuality(preferences.height);poorWindows=0;
}
int PlaybackQuality::observe(int sourceHeight,unsigned sourceFps,unsigned delivered,double seconds,bool eligible,bool late,bool starved) {
    // Two sustained poor windows, after startup, with actual lateness. Do not
    // demote paused/loading playback or let a UHD recovery become a 480p default.
    if(!eligible || sourceHeight<=1080 || !sourceFps || seconds<4 || seconds>8 || !late || delivered/seconds>=sourceFps*0.70) {poorWindows=0;return 0;}
    if(!starved && ++poorWindows<2) return 0;
    poorWindows=0;height=sourceHeight>1440?1440:1080;return height;
}
bool Library::load(const char* path) {
    FILE* f=appStorage::readFile(path);if(!f) return false;
    std::string bytes;char buffer[4096];size_t n;
    while((n=fread(buffer,1,sizeof(buffer),f))!=0 && bytes.size()+n<=128*1024) bytes.append(buffer,n);
    const bool ok=feof(f) && !ferror(f);fclose(f);
    Json document;std::string error;if(!ok || !parseJson(bytes,document,error) || document.type!=Json::Object) return false;
    Library next;readList(document.get("favorites"),next.favorites);readList(document.get("history"),next.history);
    // Ignore legacy saved searches so each launch starts with an empty Home.
    const int height=document.integer("height",SupportedVideoHeight);
    next.preferences.sponsorMute=document.integer("ps5SponsorSkip",document.integer("ps5SponsorMute",next.preferences.sponsorMute))==1;next.preferences.sponsorCategories=(unsigned)std::max(0,std::min(31,document.integer("ps5SponsorCategories",1)));next.preferences.sponsorMinimum=(unsigned)std::max(0,std::min(5,document.integer("ps5SponsorMinimum",0)));next.preferences.sponsorNotices=document.integer("ps5SponsorNotices",1)==1;next.preferences.dearrow=document.integer("ps5DeArrow",next.preferences.dearrow)==1;next.preferences.dearrowTitles=document.integer("ps5DeArrowTitles",1)==1;next.preferences.dearrowThumbnails=document.integer("ps5DeArrowThumbnails",1)==1;
    // Older React builds saved the initial 1080p ceiling even when untouched.
    next.preferences.height=(height==1080 && !document.integer("explicitQuality",0))?SupportedVideoHeight:defaultQuality(height);next.preferences.native4k=document.integer("ps5Native4k",0)==1;next.preferences.debugMetrics=document.integer("ps5Debug",0)==1;
    next.preferences.audioLanguage=document.string("audioLanguage")=="en"?"en":"original";
    const bool currentDefaults=document.integer("playbackDefaults",0)>=52;
    next.preferences.softwareCodecs=currentDefaults?document.integer("softwareCodecs",1)==1:true;
    next.preferences.preferAv1=currentDefaults && document.integer("preferAv1",0)==1;
    next.preferences.scalerThreads=currentDefaults && document.integer("scalerThreads",2)==1?1:2;
    unsigned workers=(unsigned)document.integer("ps5DecoderThreads",8);next.preferences.decoderThreads=workers==6 || workers==10?workers:8;
    next.preferences.hdrEnabled=document.integer("ps5HdrEnabled",1)==1;next.preferences.fpsCorrection=document.integer("ps5FpsCorrection",1)==1;next.preferences.communityMetrics=document.integer("ps5CommunityMetrics",1)==1;
    next.preferences.bufferLevel=(unsigned)std::max(0,std::min(3,document.integer("ps5BufferLevel",1)));
    next.preferences.maxFps=document.integer("fpsDefaults",0)>=53 && document.integer("maxFps",60)==30?30:60;
    next.preferences.fastStart=false; // Migrate v0.17: native demuxer rejected the fragmented layout.
    const int end=document.integer("endMode",0);next.preferences.endMode=end>=0 && end<=2?static_cast<EndMode>(end):EndMode::AutoNext;
    const auto seconds=document.integer("playbackMode",0)>=14?document.integer("seconds",0):0;
    if(seconds==0 || seconds==30 || seconds==60 || seconds==120 || seconds==300) next.preferences.seconds=(unsigned)seconds;
    *this=std::move(next);return true;
}
bool Library::save(const char* path) const {
    std::string bytes="{\"explicitQuality\":1,\"playbackDefaults\":52,\"fpsDefaults\":53,\"scalerThreads\":"+std::to_string(preferences.scalerThreads==1?1:2)+",\"endMode\":"+std::to_string(static_cast<int>(preferences.endMode))+",\"preferAv1\":"+std::to_string(preferences.preferAv1?1:0)+",\"audioLanguage\":"+quoteJson(preferences.audioLanguage)+",\"softwareCodecs\":"+std::to_string(preferences.softwareCodecs?1:0)+",\"maxFps\":"+std::to_string(preferences.maxFps)+",\"fastStart\":"+std::to_string(preferences.fastStart?1:0)+",\"playbackMode\":14,\"height\":"+std::to_string(defaultQuality(preferences.height))+",\"seconds\":"+std::to_string(preferences.seconds)+",\"autoplay\":"+(preferences.endMode==EndMode::AutoNext?"1":"0");
    bytes+=",\"ps5SponsorSkip\":"+std::to_string(preferences.sponsorMute?1:0)+",\"ps5SponsorCategories\":"+std::to_string(preferences.sponsorCategories)+",\"ps5SponsorMinimum\":"+std::to_string(preferences.sponsorMinimum)+",\"ps5SponsorNotices\":"+std::to_string(preferences.sponsorNotices?1:0)+",\"ps5DeArrow\":"+std::to_string(preferences.dearrow?1:0)+",\"ps5DeArrowTitles\":"+std::to_string(preferences.dearrowTitles?1:0)+",\"ps5DeArrowThumbnails\":"+std::to_string(preferences.dearrowThumbnails?1:0);
    bytes+=",\"ps5DecoderThreads\":"+std::to_string(preferences.decoderThreads)+",\"ps5Native4k\":"+std::to_string(preferences.native4k?1:0)+",\"ps5Debug\":"+std::to_string(preferences.debugMetrics?1:0);
    bytes+=",\"ps5HdrEnabled\":"+std::to_string(preferences.hdrEnabled?1:0);
    bytes+=",\"ps5FpsCorrection\":"+std::to_string(preferences.fpsCorrection?1:0)+",\"ps5CommunityMetrics\":"+std::to_string(preferences.communityMetrics?1:0);
    bytes+=",\"ps5BufferLevel\":"+std::to_string(preferences.bufferLevel);
    for(const auto& item:{std::make_pair("favorites",&favorites),std::make_pair("history",&history)}) {
        bytes+=",\""+std::string(item.first)+"\":[";bool first=true;
        for(const auto& video:*item.second) {if(!first) bytes+=",";first=false;bytes+=videoJson(video);}bytes+="]";
    }
    bytes+="}";if(bytes.size()>128*1024) return false;const std::string temporary=std::string(path)+".part";
    FILE* f=appStorage::writeFile(temporary.c_str());if(!f) return false;
    bool ok=fwrite(bytes.data(),1,bytes.size(),f)==bytes.size();if(fclose(f)!=0) ok=false;
    if(!ok || rename(temporary.c_str(),path)!=0) {remove(temporary.c_str());return false;}return true;
}
bool Library::favorite(const std::string& id) const {for(const auto& v:favorites) if(v.id==id) return true;return false;}
void Library::toggleFavorite(const Video& video) {
    if(favorite(video.id)) favorites.erase(std::remove_if(favorites.begin(),favorites.end(),[&](const Video& v){return v.id==video.id;}),favorites.end());
    else prepend(favorites,video);
}
void Library::watched(const Video& video) {auto item=video;item.resumeMs=resume(video.id);prepend(history,item);}
void Library::remember(const std::string& id,unsigned milliseconds) {for(auto& item:history) if(item.id==id) item.resumeMs=std::min(43200000u,milliseconds);}
unsigned Library::resume(const std::string& id) const {for(const auto& item:history) if(item.id==id) return item.resumeMs;return 0;}
int qualityHeight(int index) {static const int values[]={144,240,360,480,720,1080,1440,2160};return index>=0 && index<QualityCount?values[index]:240;}
int qualityIndex(int height) {for(int i=0;i<QualityCount;++i) if(qualityHeight(i)==height) return i;return -1;}
int defaultQuality(int height) {return qualityIndex(height)>=0?std::min(height,SupportedVideoHeight):SupportedVideoHeight;}
int cycleDefaultQuality(int height,int direction) {
    const int count=qualityIndex(SupportedVideoHeight)+1;
    const int index=qualityIndex(defaultQuality(height));
    return qualityHeight((index+(direction<0?count-1:1))%count);
}
int cycleQuality(int height,int direction) {int index=qualityIndex(height);if(index<0) index=1;return qualityHeight((index+(direction<0?QualityCount-1:1))%QualityCount);}
std::string qualityLabel(int height) {return std::to_string(height)+"p"+(height<=1080?"":height==1440?" (2K)":" (4K)");}
size_t videoBudget(int height) {return (height<=240?8u:height<=480?12u:16u)*1024*1024;}

namespace {
std::string searchTerm(const std::string& input) {
    const auto first=input.find_first_not_of(' ');
    if(first==std::string::npos || input.size()>Keyboard::queryLimit) return {};
    for(unsigned char ch:input) if(ch<32 || ch==127) return {};
    return input.substr(first,input.find_last_not_of(' ')-first+1);
}
bool sameSearch(const std::string& a,const std::string& b) {
    auto fold=[](char c){return c>='A' && c<='Z'?c+('a'-'A'):int(c);};
    return a.size()==b.size() && std::equal(a.begin(),a.end(),b.begin(),[&](char x,char y){return fold(x)==fold(y);});
}
}
void Keyboard::open(const std::string& path,const std::string& query) {
    *this=Keyboard{};
    value=searchTerm(query);
    FILE* file=appStorage::readFile(path.c_str());
    if(!file) return;
    char buffer[8192];
    const size_t size=fread(buffer,1,sizeof(buffer),file);
    const bool ok=feof(file) && !ferror(file);
    fclose(file);
    Json list;std::string error;
    if(!ok || !parseJson(std::string(buffer,size),list,error) || list.type!=Json::Array) return;
    for(const auto& entry:list.children) {
        if(entry.type!=Json::String) continue;
        auto term=searchTerm(entry.text);
        if(!term.empty() && std::none_of(recent.begin(),recent.end(),[&](const auto& old){return sameSearch(old,term);}))
            recent.push_back(std::move(term));
        if(recent.size()==historyLimit) break;
    }
}
bool Keyboard::remember(const std::string& path) {
    if(!submit()) return false;
    recent.erase(std::remove_if(recent.begin(),recent.end(),[&](const auto& term){return sameSearch(value,term);}),recent.end());
    recent.insert(recent.begin(),value);
    if(recent.size()>historyLimit) recent.resize(historyLimit);
    std::string bytes="[";
    for(size_t i=0;i<recent.size();++i){if(i)bytes+=',';bytes+=quoteJson(recent[i]);}
    bytes+="]";
    const auto temp=path+".part";
    FILE* file=appStorage::writeFile(temp.c_str());
    if(!file) return false;
    bool ok=fwrite(bytes.data(),1,bytes.size(),file)==bytes.size();
    if(fclose(file)!=0) ok=false;
    if(ok && rename(temp.c_str(),path.c_str())==0) return true;
    remove(temp.c_str());return false;
}
int Keyboard::firstRecent() const {return std::max(0,historyIndex-historyRows+1);}
int Keyboard::keyStart(int r,int c) {
    static constexpr int starts[]={0,3,6,14,17,20};
    return r==4?starts[c]:c*2;
}
int Keyboard::keyWidth(int r,int c) {return keyStart(r,c+1)-keyStart(r,c);}
void Keyboard::move(int dx,int dy) {
    if(!editing) {
        historyIndex=std::clamp(historyIndex+dy,-1,int(recent.size())-1);
        return;
    }
    const int nextRow=std::clamp(row+dy,0,4);
    if(nextRow==4 && row!=4) {
        letterColumn=column;
        const int center=2*column+1;
        column=0;
        while(column<4 && keyStart(4,column+1)<=center) ++column;
    }else if(row==4 && nextRow!=4){
        const int start=keyStart(4,column),end=start+keyWidth(4,column);
        column=2*letterColumn+1>=start && 2*letterColumn+1<end?letterColumn:(start+end)/4;
    }
    row=nextRow;
    column=std::clamp(column+dx,0,row==4?4:9);
}
std::string Keyboard::label(int r,int c) const {
    if(r<0 || r>4 || c<0 || c>=(r==4?5:10)) return {};
    if(r==4) {
        if(c==0)return upper?"abc":"Shift";
        if(c==1)return symbols?"ABC":"?123";
        static const char* actions[]={"Space","Delete","Search"};
        return actions[c-2];
    }
    if(r==3 && c==9)return "Clear";
    static const char* letters[]={"1234567890","qwertyuiop","asdfghjkl'","zxcvbnm,."};
    static const char* marks[]={"1234567890","!@#$%^&*()","-_=+[]{}<>","~`|\\/:;\"?"};
    char ch=(symbols?marks:letters)[r][c];
    if(!symbols && upper && ch>='a' && ch<='z') ch-=32;
    return std::string(1,ch);
}
void Keyboard::erase() {
    if(value.empty()) return;
    size_t first=value.size()-1;
    while(first && (static_cast<unsigned char>(value[first])&0xc0)==0x80) --first;
    value.resize(first);
}
bool Keyboard::submit() {
    if(!editing && historyIndex>=0 && historyIndex<int(recent.size())) value=recent[historyIndex];
    value=searchTerm(value);
    return !value.empty();
}
bool Keyboard::back() {
    if(!editing) return true;
    editing=false;historyIndex=-1;return false;
}
bool Keyboard::select() {
    if(!editing){
        if(historyIndex>=0) return submit();
        editing=true;return false;
    }
    if(row==4){
        switch(column){
            case 0: symbols=false;upper=!upper;return false;
            case 1: symbols=!symbols;return false;
            case 3: erase();return false;
            case 4: return submit();
        }
    }
    if(row==3 && column==9){value.clear();return false;}
    if(value.size()<queryLimit) value+=row==4?" ":label(row,column);
    return false;
}
size_t gridMove(size_t selected,size_t count,int dx,int dy,int columns) {
    if(!count || columns<1) return 0;
    if(selected>=count) selected=count-1;
    if(dx<0 && selected%(size_t)columns) --selected;
    if(dx>0 && selected%(size_t)columns<(size_t)columns-1 && selected+1<count) ++selected;
    if(dy<0 && selected>=(size_t)columns) selected-=columns;
    if(dy>0 && selected/(size_t)columns<(count-1)/(size_t)columns) selected=std::min(count-1,selected+(size_t)columns);
    return selected;
}
}
