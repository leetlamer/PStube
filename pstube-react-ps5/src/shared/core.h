#pragma once
#include "json.h"
#include <stdint.h>

namespace smarttube {
struct Rect { int x=0,y=0,w=0,h=0; };
struct DisplayLayout {
    int outputWidth=1920,outputHeight=1080;
    Rect safe, sidebar, content;
    int columns=0,cardWidth=0,cardHeight=0,gap=0,fontPixels=0;
    float scale=1;
};
DisplayLayout layout(int outputWidth,int outputHeight,float overscan=0.05f);
Rect fitVideo(int videoWidth,int videoHeight,Rect viewport);
struct Video { std::string id,title,channel,thumbnail;std::string badge{};unsigned resumeMs=0;std::string browseId{},browseParams{};std::string views{},published{},likes{},dislikes{},subscribers{};unsigned watchedPercent=0;std::string playbackPlaylistId{}; };
std::vector<Video> catalog(const Json& response);
struct CatalogStats { unsigned videoIds=0,watchEndpoints=0,tileHeaders=0,overlayMetadata=0,lockups=0; };
std::vector<Video> channelCatalog(const Json& response);
std::vector<Video> playlistCatalog(const Json& response);
std::string catalogContinuation(const Json& response);
CatalogStats catalogStats(const Json& response);
struct DecoderCaps {
    int maxWidth=1920,maxHeight=1080,maxFps=60;
    bool avc=false,aac=false; // Set only after actual backend capability verification.
};
inline bool hasLiveDvrWindow(const Json& format){
    const auto* duration=format.get("maxDvrDurationSec");
    if(!duration || (duration->type!=Json::Number && duration->type!=Json::String))return false;
    const auto& seconds=duration->text;
    return seconds.size()<=10 && seconds.find_first_not_of("0123456789")==std::string::npos &&
        seconds.find_first_not_of('0')!=std::string::npos;
}
struct Stream {
    int itag=0,width=0,height=0,fps=0,bitrate=0;
    std::string mime,url,cipher;
    bool adaptive=false,requiresSignature=false;
    std::string audioId{},audioLanguage{},audioName{};bool audioDefault=false,autoDubbed=false;bool bt2020Pq=false;int liveSegmentSeconds=0;bool hasDvrWindow=false;std::string lastModified{},xtags{};
};
enum class BroadcastState { Unknown, Upcoming, Ended };
enum class ViewerCheck { None, SignIn, Age, Human, Content, AccountPlayback };
inline bool retryWithAccount(bool linked,ViewerCheck check) {
    return linked && check!=ViewerCheck::None;
}
ViewerCheck viewerCheckFor(const std::string& status,const std::string& reason);
std::string youtubeWatchUrl(const std::string& id);
struct PlayerInfo {
    BroadcastState broadcast=BroadcastState::Unknown;
    std::string status,reason,title,videoId,hls,dash,sabr,sabrConfig;
    bool live=false;
    unsigned durationMs=0;
    std::vector<Stream> streams;
    std::string errorDetail{};
    std::string playbackError() const;
    bool requiresClientUpdate() const;
};
PlayerInfo playerInfo(const Json& response);
bool playerRequestsReload(const PlayerInfo& info);
enum class PlaybackRequirement { DirectMuxedAvc, Unplayable, DecoderUnverified, SignatureOrTokenResolver, DashDemuxer, SabrTransport, NoCompatibleStream };
struct PlaybackChoice { PlaybackRequirement requirement; int index=-1; };
PlaybackChoice chooseStream(const PlayerInfo& info,DecoderCaps caps,int outputHeight);
struct Request { std::string url,body,userAgent,clientName,clientVersion;std::string visitorData{},clientNumber{};std::string contentType="application/json",authorization{};bool httpGet=false;std::string accept="application/json";bool revalidatePlaylist=false; };
struct PlaybackScreen {
    unsigned width=0,height=0;
    bool valid()const{return width>=640 && width<=7680 && height>=360 && height<=4320;}
};
enum Client : unsigned { Tv, VisionOS, TvDowngraded, WebSafari, Ios };
const char* clientTag(Client client);
bool supportsAccount(Client client);
Request serviceRequest(const std::string& endpoint,const std::string& fields,
                       const std::string& authorization={},Client client=Tv);
Request searchRequest(const std::string& query,Client client=Tv,const std::string& params={});
struct PlaybackContext {
    std::string version{};
    unsigned timestamp=0;
    std::string nonce{};
    PlaybackScreen screen{};
    std::string playlistId{};
    bool reel=false;
};
Request videoInfoRequest(const std::string& id,Client client,const std::string& visitor,
                         const PlaybackContext& playback={},const std::string& token={});

// VideoInfoService.firstInfoWith, restricted to clients supported by this player.
// A viewer decision, mismatched response or transport error stops the lookup.
enum class Lookup { Playable, NextClient, Stop };
struct VideoInfoService {
    Client recent=Tv;
    template<class Fetch> bool firstPlayable(bool signedIn,Fetch fetch) {
        // Give the account both TV clients before trying public media. A public
        // success must never skip the account check on the next selection.
        constexpr Client linkedOrder[]={Tv,TvDowngraded,VisionOS,WebSafari,Ios};
        constexpr Client guestOrder[]={Tv,VisionOS,TvDowngraded,WebSafari,Ios};
        for(unsigned offset=0;offset<5;++offset){
            Client client=signedIn?linkedOrder[offset]:guestOrder[(unsigned(recent)+offset)%5];
            switch(fetch(client)){
                case Lookup::Playable: recent=client;return true;
                case Lookup::Stop: return false;
                case Lookup::NextClient: break;
            }
        }
        return false;
    }
};
}
