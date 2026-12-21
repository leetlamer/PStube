#pragma once
#include "smarttube_resolver.h"
#include "direct_refresh.h"
#include "vod_refusal.h"
#include <string_view>

namespace pstube_native {

// SmartTube validates format freshness before reuse. Direct URLs in this
// port can carry an explicit Unix expiry. Treat absent/unknown values as
// unknown and never replace a working stream based on session age alone.
inline bool mediaExpired(std::string_view url,time_t now){
    if(now<=0)return false;
    auto pos=url.find('?');
    if(pos==url.npos)return false;
    url.remove_prefix(pos+1);
    while(!url.empty()){
        auto end=url.find('&');
        auto field=url.substr(0,end);
        if(field.substr(0,7)=="expire="){
            auto digits=field.substr(7);
            if(digits.empty() || digits.size()>12)return false;
            uint64_t expiry=0;
            for(char c:digits){
                if(c<'0' || c>'9')return false;
                expiry=expiry*10+unsigned(c-'0');
            }
            return expiry && expiry<=uint64_t(now);
        }
        if(end==url.npos)break;
        url.remove_prefix(end+1);
    }
    return false;
}

inline void selectFileTrack(YouTubeSelection& selection,const FileVideoTrack& track){
    selection.videoUrl=track.url;
    selection.videoBytes=track.bytes;
    selection.videoItag=track.format.id;
    selection.width=track.format.width;
    selection.height=track.format.height;
    selection.fps=track.format.milliFps/1000;
    selection.hdr10=track.hdr;
}

// Lifetime is one user selection, including seeks and quality changes.
struct PlaybackSourceCache {
    YouTubeSelection entries[3];
    bool ready[3]{};
    bool refreshUsed=false,allowLowerReplacement=false;
    std::string rejectedUrl,rejectedAudio;
    unsigned refreshCount=0;
    int64_t lastRefreshPlayedUs=0;

    // One refresh per interruption. Only actual presented time earns another
    // attempt, so seeks and a looping startup failure cannot reset the limit.
    void observePlayback(int64_t playedUs){
        if(refreshUsed && refreshCount<3 && playedUs>=lastRefreshPlayedUs &&
           playedUs-lastRefreshPlayedUs>=60000000 && rejectedUrl.empty() && rejectedAudio.empty()){
            refreshUsed=false;
            allowLowerReplacement=false;
        }
    }
    int preferredItag=0,alternateCeiling=0;
    bool refreshingSegments=false;
    ReloadSource reload;

    // A new URL for the same representation failed at exactly the same byte
    // range in opt4. In Automatic, a mid-stream refresh can use another VP9
    // track from the new player response. Never reuse a rejected URL.
    void chooseRefreshedTrack(YouTubeSelection& selection,Log log)const{
        const FileVideoTrack* original=nullptr;
        const FileVideoTrack* alternate=nullptr;
        const auto now=time(nullptr);
        for(const auto& track:selection.fileTracks){
            const auto& format=track.format;
            if(track.url.empty() || !track.bytes || track.url==rejectedUrl || mediaExpired(track.url,now))continue;
            if(int(format.id)==preferredItag){original=&track;continue;}
            if(!alternateCeiling || track.hdr || format.height>unsigned(alternateCeiling))continue;
            if(!alternate || std::tie(format.height,format.milliFps,format.bitrate)>
                    std::tie(alternate->format.height,alternate->format.milliFps,alternate->format.bitrate))
                alternate=&track;
        }
        if(alternate){
            selectFileTrack(selection,*alternate);
            log("youtube_refresh_alternate previous=%d selected=%d height=%d",preferredItag,selection.videoItag,selection.height);
        }else if(original)selectFileTrack(selection,*original);
    }

    void discardExpired(time_t now,Log log){
        for(unsigned i=0;i<3;++i){
            if(!ready[i])continue;
            const auto& entry=entries[i];
            if(!entry.liveUrl.empty() || entry.vodSegments.sabr.itag)continue;
            bool stale=mediaExpired(entry.audioUrl,now) || mediaExpired(entry.videoUrl,now);
            for(const auto& track:entry.fileTracks)stale=stale || mediaExpired(track.url,now);
            if(stale){
                ready[i]=false;
                log("youtube_format_expired slot=%u",i);
            }
        }
    }

    bool requestRefresh(VideoDenial denial,const YouTubeSelection& current,bool stopped,
                        bool closed,int64_t lastPresented,int64_t& position,bool automatic=false,
                        VodRefusal refused={true,false},int64_t playedUs=0,int64_t seekFrom=-1){
        const bool starting=denial==VideoDenial::BeforePlayback && lastPresented<0 && position>=0;
        const bool playing=(denial==VideoDenial::CanRefresh || denial==VideoDenial::SegmentPlaying) && lastPresented>=0;
        const bool segment=denial==VideoDenial::SegmentStart || denial==VideoDenial::SegmentPlaying;
        const bool segmentStart=denial==VideoDenial::SegmentStart && lastPresented<0 && position>=0;
        if((!starting && !playing && !segmentStart) || !refused.any() || refreshUsed || refreshCount>=3 || stopped || !closed ||
           !current.liveUrl.empty() || segment!=bool(current.vodSegments.sabr.itag))return false;
        const auto& url=segment?current.vodSegments.url:current.videoUrl;
        if(url.empty() || (!segment && refused.audio && current.audioUrl.empty()))return false;
        refreshUsed=true;
        ++refreshCount;
        lastRefreshPlayedUs=playedUs;
        refreshingSegments=segment;
        // Keyframe search starts a new pass, even for a file already playing.
        // Refresh its working source without seeking back to the old picture.
        // A saved resume time alone is not evidence of earlier playback.
        const bool interruptedSeek=starting && seekFrom>=0;
        reload={current.issuer,!playing && !interruptedSeek,current.accountMedia};
        const bool canAdapt=playing || interruptedSeek || (starting && position>0);
        alternateCeiling=automatic && refused.video && !segment && canAdapt && !current.hdr10?current.height:0;
        rejectedUrl=segment || refused.video?url:std::string{};
        rejectedAudio=!segment && refused.audio?current.audioUrl:std::string{};
        preferredItag=current.videoItag;
        // Every quality can contain URLs from the same rejected player response.
        for(auto& cached:ready)cached=false;
        if(playing)position=lastPresented;
        // Re-read the issuing player configuration on the single retry.
        auto& identity=current.accountMedia?AccountPlayback:GuestPlayback;
        identity.cache.nextRefresh=0;
        return true;
    }

    // Only the very first pass with the refreshed alternate qualifies. A
    // second denial can use one lower track without another player request.
    bool tryLowerReplacement(VideoDenial denial,const YouTubeSelection& current,unsigned slot,
                             bool stopped,bool closed,int64_t lastPresented,int64_t& position,
                             bool automatic,Log log){
        const bool before=denial==VideoDenial::BeforePlayback && lastPresented<0;
        const bool early=denial==VideoDenial::CanRefresh && lastPresented>=position &&
                         position>=0 && lastPresented-position<=1000000;
        if(!allowLowerReplacement || (!before && !early) || position<0 || !automatic ||
           stopped || !closed || slot>=3 || !ready[slot] || current.hdr10 ||
           !current.liveUrl.empty() || current.vodSegments.sabr.itag ||
           current.accountMedia!=reload.accountMedia || entries[slot].metadata.id!=current.metadata.id ||
           entries[slot].videoUrl!=current.videoUrl)return false;
        allowLowerReplacement=false;
        const auto now=time(nullptr);
        if(current.audioUrl.empty() || mediaExpired(current.audioUrl,now))return false;
        auto fallback=current;
        auto& tracks=fallback.fileTracks;
        tracks.erase(std::remove_if(tracks.begin(),tracks.end(),[&](const auto& track){
            return int(track.format.id)==preferredItag || int(track.format.id)==current.videoItag ||
                   track.url==current.videoUrl || track.url.empty() || mediaExpired(track.url,now);
        }),tracks.end());
        const FileVideoTrack* lower=nullptr;
        for(const auto& track:tracks){
            const auto& f=track.format;
            if(!track.bytes || track.hdr || !f.id || !f.width || !f.height || f.milliFps<1000 ||
               f.height>1080 || int(f.height)>=current.height)continue;
            if(!lower || std::tie(f.height,f.milliFps,f.bitrate)>
               std::tie(lower->format.height,lower->format.milliFps,lower->format.bitrate))lower=&track;
        }
        if(!lower)return false;
        selectFileTrack(fallback,*lower);
        if(early)position=lastPresented;
        log("youtube_refresh_fallback previous=%d selected=%d height=%d resume_us=%lld",
            current.videoItag,fallback.videoItag,fallback.height,(long long)position);
        for(auto& cached:ready)cached=false;
        entries[slot]=std::move(fallback);
        ready[slot]=true;
        return true;
    }

    bool acquire(YouTubeSelection& selection,Log log,const char* videoId,unsigned ceiling,
                 bool& reused,const std::string& playlistId={},DirectRefresh* background=nullptr){
        unsigned slot=ceiling>1440?2:ceiling>1080?1:0;
        allowLowerReplacement=false;
        discardExpired(time(nullptr),log);
        reused=ready[slot];
        if(reused){selection=entries[slot];return true;}
        const bool refreshing=!rejectedUrl.empty() || !rejectedAudio.empty();
        bool prepared=refreshing && background && background->available();
        if(prepared)log("vod_background_refresh consuming=1");
        if(!(prepared?background->take(selection):resolveYouTube(selection,log,videoId,ceiling,playlistId,nullptr,refreshing?&reload:nullptr))){
            if(refreshing){
                log("youtube_direct_refresh result=unavailable");
                if(NativePlaybackError.empty())NativePlaybackError="Could not refresh the video stream. Try again later.";
            }
            return false;
        }
        if(refreshing){
            const bool segmented=selection.vodSegments.sabr.itag!=0;
            if(!segmented && !refreshingSegments){
                // A fresh response may still list the rejected URL. Never put it
                // back in the manual format menu or the automatic candidate set.
                auto& tracks=selection.fileTracks;
                const auto now=time(nullptr);
                tracks.erase(std::remove_if(tracks.begin(),tracks.end(),[&](const auto& track){
                    return track.url==rejectedUrl || mediaExpired(track.url,now);
                }),tracks.end());
                chooseRefreshedTrack(selection,log);
            }
            const auto& fresh=segmented?selection.vodSegments.url:selection.videoUrl;
            if(selection.metadata.id!=videoId || !selection.liveUrl.empty() ||
               selection.accountMedia!=reload.accountMedia || selection.width<=0 || selection.height<=0 ||
               selection.fps<=0 || selection.fps>60 || !selection.videoItag || !selection.audioItag ||
               (segmented && !selection.vodSegments.sabr.audioItag) ||
               fresh.empty() || fresh==rejectedUrl || mediaExpired(fresh,time(nullptr)) ||
               (!segmented && (!selection.videoBytes || !selection.audioBytes || selection.audioUrl.empty() ||
                               selection.audioUrl==rejectedAudio || mediaExpired(selection.audioUrl,time(nullptr))))){
                log("youtube_direct_refresh result=no_replacement");
                NativePlaybackError="YouTube did not provide a new video stream. Try again later.";
                return false;
            }
            log("youtube_direct_refresh result=replaced itag=%d previous_itag=%d segmented=%d",selection.videoItag,preferredItag,segmented);
            allowLowerReplacement=!segmented && alternateCeiling>0 && !selection.hdr10 &&
                                  selection.videoItag!=preferredItag;
            rejectedUrl.clear();
            rejectedAudio.clear();
        }
        entries[slot]=selection;ready[slot]=true;return true;
    }
};
}
