#pragma once
#include "player_response_stream.h"
#include "native_service_state.h"
#include "native_hdr10.h"
#include "live_dash.h"
#include <memory>
namespace pstube_native {
inline bool NativePlaybackCompleted=false;
inline std::string NativeHistoryPlaybackUrl,NativeHistoryWatchUrl;
inline int64_t NativeHistoryPositionUs=0,NativeHistoryPlayedUs=0,NativeHistoryStartUs=0,NativeHistoryDurationUs=0;
inline smarttube::BroadcastState NativeBroadcast=smarttube::BroadcastState::Unknown;
inline std::string NativeAccessToken,NativePlaybackError,NativeStoryboardSpec,NativeStoryboardVideoId;
inline bool NativeRequestedVideoLive=false;
inline smarttube::Video NativeLastVideoInfo;
struct FileVideoTrack {VideoFormat format;std::string url;uint64_t bytes=0;bool hdr=false;};
struct ReloadSource {
    smarttube::Client previous=smarttube::Tv;
    bool beforePlayback=false,accountMedia=false;
};
struct YouTubeSelection {smarttube::Client issuer=smarttube::Tv;bool accountMedia=false;LiveAdaptiveVideo vodSegments;std::vector<FileVideoTrack> fileTracks;std::vector<LiveAdaptiveVideo> liveTracks;smarttube::Request liveInventoryRequest;std::shared_ptr<CURL> liveInventoryConnection;LiveAdaptiveVideo adaptiveLive,directLive,intermediateLive;std::vector<std::pair<std::string,std::string>> liveDash;unsigned livePlaylistEdge=0,awaitingLiveHeight=0;bool hdr10=false;smarttube::Video metadata;std::string description,storyboard,liveUrl,historyPlaybackUrl,historyWatchUrl;std::string videoUrl,audioUrl,agent;uint64_t videoBytes=0,audioBytes=0;int width=0,height=0,fps=0,videoItag=0,audioItag=0;int64_t durationUs=0;};
inline void retainLiveDash(YouTubeSelection& source,const smarttube::PlayerInfo& info,const smarttube::Request& request){
    if(info.status!="OK" || !info.live || !safeDashUrl(info.dash) || source.liveDash.size()>=3)return;
    for(const auto& offer:source.liveDash)if(offer.first==info.dash)return;
    source.liveDash.emplace_back(info.dash,request.userAgent);
}
inline void updateNativeStoryboard(const YouTubeSelection& source){NativeHistoryDurationUs=source.durationUs;NativeHistoryPlaybackUrl=source.historyPlaybackUrl;NativeHistoryWatchUrl=source.historyWatchUrl;if(!source.storyboard.empty()){NativeStoryboardSpec=source.storyboard;NativeStoryboardVideoId=source.metadata.id;}else if(NativeStoryboardVideoId!=source.metadata.id){NativeStoryboardSpec.clear();NativeStoryboardVideoId=source.metadata.id;}}
inline uint64_t ytLength(const smarttube::Json& json,int itag,const std::string& url){auto* data=json.get("streamingData");auto* formats=data?data->get("adaptiveFormats"):nullptr;if(!formats || url.empty())return 0;
    uint64_t found=0;for(const auto& item:formats->children)if(item.integer("itag")==itag){const auto* candidate=item.get("url");if(!candidate || candidate->type!=smarttube::Json::String || candidate->text!=url)continue;std::string text=item.string("contentLength");if(text.empty())return 0;char* end=nullptr;errno=0;unsigned long long n=strtoull(text.c_str(),&end,10);if(errno || !end || *end || !n || n>INT64_MAX || (found && found!=n))return 0;found=n;}return found;}
inline bool validTestVideoId(const char* text){
    if(!text || strlen(text)!=11)return false;
    for(unsigned i=0;i<11;++i){char c=text[i];if(!((c>='a' && c<='z') || (c>='A' && c<='Z') || (c>='0' && c<='9') || c=='_' || c=='-'))return false;}
    return true;
}
}
#include "tv_config_fetch.h"
#include "playback_nonce.h"
namespace pstube_native {
// Keep visitor data, configuration lifetime and client preference together.
// Changing account slots must not discard the independent Guest session.
struct PlaybackIdentity {
    TvConfigCache cache;
    std::string visitor;
    smarttube::VideoInfoService clients;
    smarttube::PlaybackContext prepare(Log log,CURLSH* cookies,const std::string& playlist,std::atomic<bool>* cancel=nullptr,
                                       smarttube::PlaybackScreen screen=NativeLiveScreen){
        std::string issued;
        cache.refresh(time(nullptr),log,cookies,&issued,cancel);
        if(!issued.empty())visitor=std::move(issued);
        if(visitor.empty())cache.nextRefresh=0;
        return {cache.config.version,cache.config.timestamp,{},screen,playlist};
    }
};
inline PlaybackIdentity GuestPlayback,AccountPlayback;
inline void resetTvPlaybackSession(){AccountPlayback={};}
inline const std::string& activeTvVisitor(){
    return NativeAccessToken.empty()?GuestPlayback.visitor:AccountPlayback.visitor;
}

// Snapshot on the playback thread. The refresh worker cannot publish UI,
// account, history or feature changes while the current decoder is running.
struct RefreshContext {
    PlaybackIdentity guest=GuestPlayback,account=AccountPlayback;
    std::string token=NativeAccessToken,error;
    smarttube::PlaybackScreen screen=NativeLiveScreen;
    smarttube::BroadcastState broadcast=smarttube::BroadcastState::Unknown;
    bool hdr=NativeHdrEnabled && NativeHdrEligible && !NativeHdrFailedForVideo;
    std::atomic<bool> cancelled{false};
};
inline bool loadSmartTubeFormats(YouTubeSelection& selection,Log log,const char* videoId,unsigned maxHeight,
                                 const smarttube::PlaybackContext& playback,smarttube::Client client,
                                 smarttube::Lookup& outcome,std::string& visitor,CURLSH* session,CURL* publicConnection,
                                 RefreshContext* refresh=nullptr){
    auto& error=refresh?refresh->error:NativePlaybackError;
    auto& broadcast=refresh?refresh->broadcast:NativeBroadcast;
    const auto& token=refresh?refresh->token:NativeAccessToken;
    const bool hdrAllowed=refresh?refresh->hdr:(NativeHdrEnabled && NativeHdrEligible && !NativeHdrFailedForVideo);
    outcome=smarttube::Lookup::Stop;
    const bool authenticated=!token.empty() && smarttube::supportsAccount(client);
    error.clear();
    broadcast=smarttube::BroadcastState::Unknown;
    selection={};
    if(!refresh){NativeLastVideoInfo={};NativeVideoDescription.clear();}
    if(maxHeight!=1080 && maxHeight!=1440 && maxHeight!=2160)return false;unsigned maxWidth=maxHeight==2160?3840:maxHeight==1440?2560:1920;
    if(!validTestVideoId(videoId))return false;
    if(!refresh && NativeFeaturesVideoId!=videoId){NativeFeaturesVideoId=videoId;++NativeCommentRevision;NativeComments.clear();NativeCommentsVideoId.clear();NativeCommentsContinuation.clear();NativeCommentsStatus.clear();NativeCommentSelected=0;NativeFeatures={};NativeNextFetched=false;NativeChannelImage.reset();NativeCaptions.clear();NativeCaptionIndex=-1;NativeFeatureStatus.clear();NativeOpenChannel.clear();}
    auto request=smarttube::videoInfoRequest(videoId,client,visitor,playback,authenticated?token:std::string{});
    if(request.url.empty())return false;
    std::string body;
    PlayerResponseStream parser;
    long status=0;
    bool fetched=ytFetch(request,body,log,refresh?&refresh->cancelled:nullptr,PlayerResponseStream::WireLimit,
        PlayerResponseStream::write,&parser,10,session,nullptr,false,nullptr,nullptr,&status,nullptr,publicConnection);
    bool parsed=fetched && parser.finish();
    log("native_player_load route=%s timestamp=%u authenticated=%d http=%ld parsed=%d player_bytes=%zu visitor=%d playlist=%d",
        smarttube::clientTag(client),playback.timestamp,authenticated,status,parsed,parser.received,!request.visitorData.empty(),!playback.playlistId.empty());
    if(!parsed){
        if(error.empty())error="Could not load the YouTube player response.";
        return false;
    }
    auto json=std::move(parser.root);
    auto info=smarttube::playerInfo(json);
    if((!info.videoId.empty() || info.status=="OK") && info.videoId!=videoId){
        log("youtube_profile_mismatch requested=%.11s returned=%.11s",videoId,info.videoId.c_str());
        error="The player response belongs to a different video.";
        return false;
    }
    const auto* context=json.get("responseContext");
    const auto* loggedOut=context?context->get("loggedOut"):nullptr;
    if(authenticated && info.status=="OK" && (parser.serviceLogin==0 ||
            (loggedOut && loggedOut->type==smarttube::Json::Bool && loggedOut->text=="true"))){
        error="YouTube did not recognize the selected account for playback.";
        log("native_player_session recognized=0");
        return false;
    }
    if(context && info.status=="OK"){
        auto issued=context->string("visitorData");
        if(!issued.empty() && issued.size()<=8192 &&
           issued.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_-.~%+/=")==issued.npos)
            visitor=std::move(issued);
    }
    if(refresh && info.live)return false;
    if(info.videoId==videoId && info.live)NativeRequestedVideoLive=true;
    if(authenticated)log("native_signed_player_response route=%s service_login=%d hls=%d dash=%d formats=%zu",
        request.clientName.c_str(),parser.serviceLogin,!info.hls.empty(),!info.dash.empty(),info.streams.size());
    if(!refresh)NativeFeatures.player(json);
    log("youtube_profile profile=%s status=%.80s streams=%zu id=%.11s live_flag=%d ended=%d hls=%d reason=%.180s",request.clientName.c_str(),info.status.c_str(),info.streams.size(),videoId,info.live,info.broadcast==smarttube::BroadcastState::Ended,!info.hls.empty(),info.reason.c_str());if(info.status=="OK" && info.videoId==videoId && info.broadcast==smarttube::BroadcastState::Ended)
        broadcast=info.broadcast; // Still try the replay formats before showing the ended poster.
    if(info.status=="OK" && info.videoId==videoId && info.live){
        for(const auto& offer:parser.highOffers)log("native_live_high_offer profile=%u %s",unsigned(client),offer.c_str());
        retainLiveDash(selection,info,request);
        considerLiveRoutes(selection.adaptiveLive,selection.directLive,info,request,maxHeight,&selection.intermediateLive,&selection.liveTracks);
        log("native_live_formats profile=%u offered_edge=%d compatible_edge=%u",unsigned(client),parser.offeredVideoEdge,selection.adaptiveLive.quality());
    }
    if(info.status=="OK" && info.videoId==videoId && info.live && safeDashUrl(info.hls)){
        error.clear();
        if(!authenticated)selection.liveInventoryRequest=request;
        selection.liveUrl=info.hls;selection.height=int(maxHeight);selection.agent=request.userAgent;selection.metadata.id=videoId;selection.metadata.title=info.title;NativeFeatures.apply(selection.metadata);NativeLastVideoInfo=selection.metadata;log("native_live_manifest_detected supported_playback=1 experimental_avc_aac=1");return true;}if(info.status!="OK"){
        error=info.playbackError();
        const auto check=smarttube::viewerCheckFor(info.status,error);
        const bool updateRequired=info.requiresClientUpdate();
        log("youtube_playback_denial authenticated=%d has_detail=%d age=%d human=%d client_update=%d",
            !request.authorization.empty(),!info.errorDetail.empty(),check==smarttube::ViewerCheck::Age,check==smarttube::ViewerCheck::Human,updateRequired);
        if((info.videoId.empty() || info.videoId==videoId) && info.broadcast!=smarttube::BroadcastState::Unknown)broadcast=info.broadcast;
        if(check!=smarttube::ViewerCheck::None){
            if(check==smarttube::ViewerCheck::Age)error="YouTube requires age confirmation for this video.";
            else if(check==smarttube::ViewerCheck::Human)error="YouTube requested a human verification check.";
            else error="YouTube requires confirmation before playing this video.";
            return false;
        }
        if(updateRequired || smarttube::playerRequestsReload(info))outcome=smarttube::Lookup::NextClient;
        return false;
    }
    if(broadcast==smarttube::BroadcastState::Unknown)outcome=smarttube::Lookup::NextClient;
    if(info.live){
        error="YouTube did not supply a supported live playlist.";
        // A DVR track with a content length is still a live stream.
        log("native_live_tracks_retained direct_edge=%u adaptive_edge=%u dash_manifests=%zu",
            selection.directLive.quality(),selection.adaptiveLive.quality(),selection.liveDash.size());
        return false;
    }
    std::vector<FileVideoTrack> fileTracks;
    int v=-1,a=-1,vs=-1,as=-1,aac=-1,aacScore=-1;unsigned signature=0,hdrStreams=0,maxVp9Height=0;
    for(size_t i=0;i<info.streams.size();++i){const auto& s=info.streams[i];if(s.requiresSignature){++signature;continue;}if(!s.adaptive || !nativeGoogleMediaOrigin(s.url))continue;
        bool vp9=s.mime.find("vp9")!=std::string::npos || s.mime.find("vp09")!=std::string::npos;bool hdr=s.mime.find("vp09.02")!=std::string::npos || s.mime.find("vp9.2")!=std::string::npos;if(vp9){maxVp9Height=std::max(maxVp9Height,unsigned(std::max(0,s.height)));if(hdr)++hdrStreams;}
        if(vp9 && (!hdr || (hdrAllowed && s.bt2020Pq && s.height>=1440)) && (s.mime.find("video/webm")!=std::string::npos || s.mime.find("video/mp4")!=std::string::npos) && s.height>=360 && s.height<=static_cast<int>(maxHeight) && s.width>0 && s.width<=static_cast<int>(maxWidth) && s.fps>0 && s.fps<=60 && ytLength(json,s.itag,s.url)){
            if(fileTracks.size()<64)fileTracks.push_back({{VideoDelivery::File,unsigned(s.width),unsigned(s.height),
                unsigned(s.fps)*1000,unsigned(std::max(0,s.bitrate)),unsigned(s.itag),hdr?"VP9 HDR":"VP9"},s.url,ytLength(json,s.itag,s.url),hdr});
            int score=s.height*100+s.fps+(hdr?64:0);if(score>vs){vs=score;v=static_cast<int>(i);}}
        if(s.mime.find("audio/mp4")!=std::string::npos && s.mime.find("mp4a")!=std::string::npos && !s.autoDubbed && ytLength(json,s.itag,s.url)){int score=s.bitrate+(s.audioDefault?1000000:0);if(score>aacScore){aacScore=score;aac=static_cast<int>(i);}}
        if(s.mime.find("audio/webm")!=std::string::npos && s.mime.find("opus")!=std::string::npos && !s.autoDubbed && ytLength(json,s.itag,s.url)){int score=s.bitrate+(s.audioDefault?1000000:0);if(score>as){as=score;a=static_cast<int>(i);}}
    }
    if(aac>=0)a=aac;
    unsigned directUrls=0,listedVp9=0,listedAudio=0;
    for(const auto& stream:info.streams){
        directUrls+=stream.adaptive && stream.url.rfind("https://",0)==0;
        listedVp9+=stream.mime.find("vp9")!=stream.mime.npos || stream.mime.find("vp09")!=stream.mime.npos;
        listedAudio+=stream.mime.rfind("audio/",0)==0;
    }
    log("youtube_candidates video=%d audio=%d signature_required=%u max_offered_vp9_height=%u hdr_streams=%u requested_height=%u direct_urls=%u vp9_listed=%u audio_listed=%u sabr_endpoint=%d sabr_config=%d dash=%d",
        v,a,signature,maxVp9Height,hdrStreams,maxHeight,directUrls,listedVp9,listedAudio,
        nativeGoogleMediaOrigin(info.sabr),!info.sabrConfig.empty(),!info.dash.empty());
    YouTubeSelection candidate;
    candidate.issuer=client;
    candidate.accountMedia=authenticated;
    if(v<0 || a<0){
        chooseSabrPair(candidate.vodSegments,info,request,maxHeight,true);
        const auto& pair=candidate.vodSegments.sabr;
        if(pair.itag && pair.audioItag){
            v=a=-1;
            for(size_t i=0;i<info.streams.size();++i){
                const auto& stream=info.streams[i];
                if(!stream.adaptive)continue;
                const auto format=sabrFormat(stream.itag,stream.lastModified,stream.xtags);
                if(format==pair.video)v=int(i);
                if(format==pair.audio && !stream.autoDubbed)a=int(i);
            }
            if(v<0 || a<0)return false;
            log("vod_segment_route video_itag=%u audio_itag=%u height=%u",pair.itag,pair.audioItag,candidate.vodSegments.height);
        }else{
            error=signature && signature==info.streams.size()?"YouTube returned only formats that require player signature processing.":
                directUrls?"YouTube did not supply a playable video and audio pair.":
                "YouTube listed formats without a supported media source.";
            return false;
        }
    }else candidate.fileTracks=std::move(fileTracks);
    const auto& video=info.streams[v];const auto& audio=info.streams[a];
    candidate.hdr10=video.bt2020Pq && (video.mime.find("vp09.02")!=std::string::npos || video.mime.find("vp9.2")!=std::string::npos);
    if(auto* boards=json.get("storyboards"))if(auto* renderer=boards->get("playerStoryboardSpecRenderer"))candidate.storyboard=renderer->string("spec");
    if(authenticated)if(auto* tracking=json.get("playbackTracking")){if(auto* item=tracking->get("videostatsPlaybackUrl"))candidate.historyPlaybackUrl=item->string("baseUrl");if(auto* item=tracking->get("videostatsWatchtimeUrl"))candidate.historyWatchUrl=item->string("baseUrl");}
    log("youtube_tracking_available playback=%d watchtime=%d profile=%u authenticated=%d",!candidate.historyPlaybackUrl.empty(),!candidate.historyWatchUrl.empty(),unsigned(client),authenticated);candidate.metadata.id=videoId;candidate.metadata.title=info.title;
    if(auto* details=json.get("videoDetails")){candidate.durationUs=std::min(43200u,probe::SeekStoryboard::number(details->string("lengthSeconds")))*1000000LL;candidate.description=details->string("shortDescription").substr(0,4096);candidate.metadata.channel=details->string("author");candidate.metadata.views=details->string("viewCount");}
    if(auto* micro=json.get("microformat"))if(auto* details=micro->get("playerMicroformatRenderer"))candidate.metadata.published=details->string("publishDate");
    if(!refresh)NativeFeatures.apply(candidate.metadata);
    candidate.videoUrl=video.url;candidate.audioUrl=audio.url;candidate.agent=request.userAgent;candidate.videoBytes=ytLength(json,video.itag,video.url);candidate.audioBytes=ytLength(json,audio.itag,audio.url);candidate.width=video.width;candidate.height=video.height;candidate.fps=video.fps;candidate.videoItag=video.itag;candidate.audioItag=audio.itag;
    log("youtube_selected video_itag=%d audio_itag=%d width=%d height=%d fps=%d video_bytes=%llu audio_bytes=%llu",video.itag,audio.itag,video.width,video.height,video.fps,(unsigned long long)candidate.videoBytes,(unsigned long long)candidate.audioBytes);if(candidate.height>selection.height || (candidate.height==selection.height && candidate.fps>selection.fps))selection=std::move(candidate);
    if(selection.height>0){error.clear();if(refresh)return true;if(NativeBrandingTitles.count(selection.metadata.id))selection.metadata.title=NativeBrandingTitles[selection.metadata.id];NativeLastVideoInfo=selection.metadata;NativeVideoDescription=selection.description;updateNativeStoryboard(selection);return true;}return false;
}
inline bool resolveYouTube(YouTubeSelection& selection,Log log,const char* videoId="aqz-KE-bpKQ",unsigned maxHeight=1440,const std::string& playlistId={},RefreshContext* refresh=nullptr,const ReloadSource* reload=nullptr){
    if(!validTestVideoId(videoId)){selection={};return false;}
    const bool signedIn=!(refresh?refresh->token:NativeAccessToken).empty();
    auto& guest=refresh?refresh->guest:GuestPlayback;
    auto& account=refresh?refresh->account:AccountPlayback;
    auto& identity=signedIn?account:guest;
    auto* cancel=refresh?&refresh->cancelled:nullptr;
    auto screen=refresh?refresh->screen:NativeLiveScreen;
    if(reload && reload->accountMedia && !signedIn)return false;
    PlaybackTvSession cookies(signedIn);
    auto primary=identity.prepare(log,cookies.handle,playlistId,cancel,screen);
    smarttube::PlaybackContext publicMedia;
    bool preparedPublic=false;
    // Reuse only the public player connection for sequential profile attempts.
    // Account cookies and authenticated calls keep their separate lifetime.
    std::unique_ptr<CURL,decltype(&curl_easy_cleanup)> publicConnection(nullptr,curl_easy_cleanup);
    // SmartTube distinguishes a failure before the first picture from an
    // interrupted playable stream. Keep recovery local to this selection.
    auto retryOrder=identity.clients;
    if(reload && !signedIn)retryOrder.recent=reload->previous;
    auto& order=reload?retryOrder:identity.clients;
    return order.firstPlayable(signedIn,[&](smarttube::Client client){
        if(cancel && cancel->load())return smarttube::Lookup::Stop;
        const bool publicFallback=signedIn && !smarttube::supportsAccount(client);
        if(reload){
            // Keep the normal account checks, including when the original
            // selection was a public fallback. Never downgrade account media.
            if(reload->accountMedia && publicFallback)return smarttube::Lookup::Stop;
            const bool sameViewer=reload->accountMedia==(signedIn && !publicFallback);
            if(reload->beforePlayback && client==reload->previous && sameViewer){
                log("vod_reload next_client=1 prior=%s",smarttube::clientTag(client));
                return smarttube::Lookup::NextClient;
            }
        }
        if(publicFallback && !preparedPublic){
            // Separate page, visitor and playback nonce. Never forward a linked
            // playlist, cookie jar or bearer token to a public media profile.
            publicMedia=guest.prepare(log,nullptr,{},cancel,screen);
            preparedPublic=true;
        }
        auto& visitor=publicFallback?guest.visitor:identity.visitor;
        smarttube::Lookup outcome;
        // FormatInfoWrapper.firstInfoWith assigns a fresh CPN per player call.
        auto& playback=publicFallback?publicMedia:primary;
        playback.nonce=newPlaybackNonce();
        const bool publicRequest=!signedIn || publicFallback;
        if(publicRequest && !publicConnection)publicConnection.reset(curl_easy_init());
        bool ok=loadSmartTubeFormats(selection,log,videoId,maxHeight,playback,
                                     client,outcome,visitor,publicFallback?nullptr:cookies.handle,
                                     publicRequest?publicConnection.get():nullptr,refresh);
        if(ok && publicFallback && !reload)guest.clients.recent=client;
        log("smarttube_lookup client=%s playable=%d next=%d public_fallback=%d",smarttube::clientTag(client),ok,
            !ok && outcome==smarttube::Lookup::NextClient,publicFallback);
        return ok?smarttube::Lookup::Playable:outcome;
    });
}
}
