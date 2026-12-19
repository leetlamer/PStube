#pragma once
#include "../../src/shared/core.h"
#include "../../src/catalog_shelves.h"
#include <stdint.h>
#include <string.h>
namespace pstube_native {
// Extract bounded renderer objects across arbitrary network chunk boundaries.
// Never retain the entire search document or a DOM for the entire response.
class CatalogStream {
    void (*log)(const char*,...);bool quoted=false,escaped=false,capturing=false,discard=false,scalar=false;
    unsigned outerDepth=0,shelfDepth=0;unsigned depth=0,tokenLength=0,expect=0;char token[64]{};const char* pending=nullptr;const char* active=nullptr;
    std::string object;size_t milestone=1024u*1024;
    static const char* renderer(const char* s){for(const char* key:{"continuationItemRenderer","nextContinuationData","reloadContinuationData","shortsLockupViewModel","reelItemRenderer","videoRenderer","channelVideoPlayerRenderer","playlistVideoRenderer","gridVideoRenderer","compactVideoRenderer","videoWithContextRenderer","tileRenderer","lockupViewModel","channelRenderer","gridChannelRenderer","playlistRenderer","gridPlaylistRenderer"})if(!strcmp(key,s))return key;return nullptr;}
    static bool validId(const std::string& id){if(id.size()!=11)return false;for(char c:id)if(!((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='_'||c=='-'))return false;return true;}
    using ChannelSink=void (*)(void*,smarttube::Video&&);
    ChannelSink channelSink=nullptr;
    void* channelContext=nullptr;
    unsigned catalogKind=0;size_t itemLimit=24;bool shelfMode=false,newShelf=false,reelShelf=false;std::string pendingTitle;size_t currentShelf=SIZE_MAX;
    bool subscriptions=false,selectedTab=false;
    unsigned tabDepth=0,sectionDepth=0,continuationsDepth=0;
    size_t tabStart=0;
    std::string tabNext;
    static void clipUtf8(std::string& value,size_t limit){
        if(value.size()<=limit)return;
        while(limit && (static_cast<unsigned char>(value[limit])&0xc0)==0x80)--limit;
        value.resize(limit);
    }
    // A TV subscriptions page also embeds hundreds of unrelated channel tabs.
    // Commit a tab at its closing brace so "selected" can follow the content.
    void scopeValue(char c){
        if(c=='{' && !tabDepth && !strcmp(token,"tabRenderer")){
            tabDepth=outerDepth+1;
            tabStart=videos.size();
            selectedTab=false;
            tabNext.clear();
        }else if(tabDepth && outerDepth==tabDepth && !strcmp(token,"selected")){
            selectedTab=c=='t';
        }else if(c=='{' && !sectionDepth &&
                 (!strcmp(token,"sectionListRenderer") || !strcmp(token,"sectionListContinuation"))){
            sectionDepth=outerDepth+1;
        }else if(c=='[' && sectionDepth && outerDepth==sectionDepth && !strcmp(token,"continuations")){
            continuationsDepth=outerDepth+1;
        }
    }
    void closeScope(){
        if(outerDepth<continuationsDepth)continuationsDepth=0;
        if(outerDepth<sectionDepth)sectionDepth=0;
        if(tabDepth && outerDepth<tabDepth){
            if(selectedTab)continuation=std::move(tabNext);
            else videos.resize(tabStart);
            tabDepth=0;
        }
    }
    void completed(){++objects;if(discard){++oversizedObjects;return;}
        smarttube::Json json;std::string error;bool ok=smarttube::parseJson(object,json,error);if(!ok){++parseFailures;return;}
        if(!strcmp(active,"continuationItemRenderer") || !strcmp(active,"nextContinuationData") || !strcmp(active,"reloadContinuationData")){
            if(subscriptions && (strcmp(active,"nextContinuationData") || !continuationsDepth ||
                                 outerDepth!=continuationsDepth+1))return;
            auto next=smarttube::catalogContinuation(json);
            if(next.empty())next=json.string("continuation");
            if(!next.empty() && next.size()<=16384){
                if(subscriptions && tabDepth)tabNext=next;
                else if(shelfDepth && !shelves.empty())shelves.back().continuation=next;
                else continuation=next;
            }
            return;
        }
        if(subscriptions && !sectionDepth)return;
        if(!strcmp(active,"headerRenderer") || !strcmp(active,"shelfHeaderRenderer") || !strcmp(active,"title")){
            const auto* header=!strcmp(active,"headerRenderer")?json.get("shelfHeaderRenderer"):&json;
            auto title=!strcmp(active,"title")?smarttube::nodeText(&json):header?smarttube::nodeText(header->get("title")):std::string();
            if(title.empty() && header){auto* avatar=header->get("avatarLockup");avatar=avatar?avatar->get("avatarLockupRenderer"):nullptr;title=avatar?smarttube::nodeText(avatar->get("title")):std::string();}
            if(!title.empty() && title.size()<256){pendingTitle=title;if(currentShelf<shelves.size())shelves[currentShelf].title=title;if(log)log("catalog_shelf_title bytes=%zu after_items=%d",title.size(),currentShelf<shelves.size());}return;}

        auto found=catalogKind==1?smarttube::channelCatalog(json):catalogKind==2?smarttube::playlistCatalog(json):smarttube::catalog(json);for(auto& video:found){
            if(subscriptions && video.channel.empty() && !strcmp(active,"tileRenderer")){
                // TV bylines are often plain text, with statistics on the next line.
                auto* data=json.get("metadata");
                data=data?data->get("tileMetadataRenderer"):nullptr;
                auto* lines=data?data->get("lines"):nullptr;
                if(lines && lines->children.size()>=2){
                    auto* line=lines->children.front().get("lineRenderer");
                    auto* parts=line?line->get("items"):nullptr;
                    if(parts && parts->children.size()==1){
                        auto* part=parts->children.front().get("lineItemRenderer");
                        auto name=part?smarttube::nodeText(part->get("text")):std::string{};
                        if(!name.empty() && (video.views==name || video.views.compare(0,name.size()+4,name+" · ")==0)){
                            auto details=video.views.substr(name.size());
                            if(!details.empty())details.erase(0,4);
                            video.views=std::move(details);
                            video.channel=std::move(name);
                        }
                    }
                }
            }
            if(channelSink){
                if(!video.browseId.empty())channelSink(channelContext,std::move(video));
                continue;
            }
            if(videos.size()>=itemLimit)break;if(catalogKind?video.browseId.empty():!validId(video.id))continue;bool duplicate=false;for(const auto& prior:videos)if(prior.id==video.id)duplicate=true;
            if(!duplicate){if(!strcmp(active,"shortsLockupViewModel") || !strcmp(active,"reelItemRenderer"))video.badge="SHORTS";clipUtf8(video.title,256);clipUtf8(video.channel,128);if(!catalogKind && video.thumbnail.find(".jpg")==std::string::npos)video.thumbnail.clear();if(shelfMode){if(newShelf || shelves.empty()){if(shelves.size()>=40)return;shelves.push_back({pendingTitle.empty()?"Featured videos":pendingTitle,videos.size(),0,0,{},reelShelf});currentShelf=shelves.size()-1;newShelf=false;}++shelves.back().count;}videos.push_back(std::move(video));}}
        if(log && !channelSink)log("catalog_stream_object type=%s bytes=%zu results=%u",active,object.size(),static_cast<unsigned>(videos.size()));
    }
public:
    static constexpr size_t ObjectLimit=64u*1024,WireLimit=8u*1024*1024;
    size_t received=0,maxRetained=0;unsigned objects=0,oversizedObjects=0,parseFailures=0;bool exceeded=false;
    std::string continuation;std::vector<smarttube::Video> videos;std::vector<smarttube::Shelf> shelves;
    explicit CatalogStream(void (*logger)(const char*,...),size_t limit=24,bool rows=false,unsigned kind=0):log(logger),catalogKind(kind),itemLimit(std::max(size_t(1),std::min(size_t(1000),limit))),shelfMode(rows){}
    void subscriptionFeed(){subscriptions=true;}
    // Channel rows go straight to the directory. The object and wire bounds
    // still apply, while the display-card limit is irrelevant to this feed.
    void streamChannels(ChannelSink sink,void* context){channelSink=sink;channelContext=context;}
    static constexpr size_t DirectoryWireLimit=16u*1024*1024;
    bool finish(){for(auto& row:shelves)smarttube::classifyShelf(row,videos);return !exceeded && !capturing && !quoted && (!subscriptions || !outerDepth);}
    size_t append(const char* bytes,size_t count){if(count>(channelSink?DirectoryWireLimit:WireLimit)-received){exceeded=true;return 0;}received+=count;
        for(size_t i=0;i<count;++i){char c=bytes[i];
            if(capturing){if(!discard){if(object.size()>=ObjectLimit)discard=true;else {object.push_back(c);if(object.size()>maxRetained)maxRetained=object.size();}}
                if(quoted){if(escaped)escaped=false;else if(c=='\\')escaped=true;else if(c=='"'){quoted=false;if(scalar){completed();capturing=false;scalar=false;object.clear();pending=nullptr;expect=0;}}}
                else if(c=='"')quoted=true;else if(c=='{'||c=='[')++depth;else if(c=='}'||c==']'){if(!depth)return 0;if(!--depth){completed();capturing=false;object.clear();pending=nullptr;expect=0;}}
                continue;
            }
            if(quoted){if(escaped){escaped=false;tokenLength=sizeof(token);}else if(c=='\\')escaped=true;else if(c=='"'){quoted=false;pending=nullptr;if(tokenLength<sizeof(token)){token[tokenLength]=0;if(shelfMode && (!strcmp(token,"shelfRenderer") || !strcmp(token,"richShelfRenderer") || !strcmp(token,"reelShelfRenderer"))){reelShelf=!strcmp(token,"reelShelfRenderer");newShelf=true;shelfDepth=outerDepth+1;pendingTitle.clear();currentShelf=SIZE_MAX;}pending=renderer(token);if(catalogKind==1 && (!strcmp(token,"tabRenderer") || !strcmp(token,"expandableTabRenderer") || !strcmp(token,"guideEntryRenderer")))pending=!strcmp(token,"guideEntryRenderer")?"guideEntryRenderer":"channelTab";if(shelfMode && shelfDepth && ((!strcmp(token,"title") && outerDepth==shelfDepth) || !strcmp(token,"headerRenderer") || !strcmp(token,"shelfHeaderRenderer")))pending=!strcmp(token,"title")?"title":!strcmp(token,"headerRenderer")?"headerRenderer":"shelfHeaderRenderer";}expect=(pending || (subscriptions && tokenLength<sizeof(token)))?1:0;}else if(tokenLength<sizeof(token))token[tokenLength++]=c;continue;}
            if(c==' '||c=='\n'||c=='\r'||c=='\t')continue;
            if(expect==1 && c==':'){expect=2;continue;}
            if(expect==2 && c=='"' && pending && !strcmp(pending,"title")){active=pending;capturing=true;scalar=true;discard=false;quoted=true;escaped=false;object="\"";expect=0;continue;}
            if(expect==2 && subscriptions && !pending)scopeValue(c);
            if(expect==2 && pending && c=='{'){active=pending;scalar=false;capturing=true;discard=false;depth=1;quoted=escaped=false;object="{";expect=0;continue;}
            if(c=='{' || c=='[')++outerDepth;else if(c=='}' || c==']'){if(outerDepth)--outerDepth;if(subscriptions)closeScope();if(shelfDepth && outerDepth<shelfDepth)shelfDepth=0;}expect=0;pending=nullptr;if(c=='"'){quoted=true;escaped=false;tokenLength=0;}
        }
        if(received>=milestone){if(log)log("catalog_stream_progress received=%zu retained_max=%zu results=%u",received,maxRetained,static_cast<unsigned>(videos.size()));while(milestone<=received)milestone+=1024u*1024;}return count;
    }
    static size_t write(char* bytes,size_t size,size_t n,void* context){if(size && n>SIZE_MAX/size)return 0;return static_cast<CatalogStream*>(context)->append(bytes,size*n);}
};
}
