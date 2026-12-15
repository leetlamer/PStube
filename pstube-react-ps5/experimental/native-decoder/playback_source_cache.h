#pragma once
#include "smarttube_resolver.h"

namespace pstube_native {
enum class VideoDenial { None, Forbidden, CanRefresh };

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
    bool refreshUsed=false;
    std::string rejectedUrl;
    int preferredItag=0;

    bool requestRefresh(VideoDenial denial,const YouTubeSelection& current,bool stopped,
                        bool closed,int64_t lastPresented,int64_t& position){
        if(denial!=VideoDenial::CanRefresh || refreshUsed || stopped || !closed || lastPresented<0 ||
           !current.liveUrl.empty() || current.vodSegments.sabr.itag || current.videoUrl.empty())return false;
        refreshUsed=true;
        rejectedUrl=current.videoUrl;
        preferredItag=current.videoItag;
        // Every quality can contain URLs from the same rejected player response.
        for(auto& cached:ready)cached=false;
        position=lastPresented;
        return true;
    }

    bool acquire(YouTubeSelection& selection,Log log,const char* videoId,unsigned ceiling,
                 bool& reused,const std::string& playlistId={}){
        unsigned slot=ceiling>1440?2:ceiling>1080?1:0;
        reused=ready[slot];
        if(reused){selection=entries[slot];return true;}
        const bool refreshing=!rejectedUrl.empty();
        if(!resolveYouTube(selection,log,videoId,ceiling,playlistId)){
            if(refreshing){
                log("youtube_direct_refresh result=unavailable");
                if(NativePlaybackError.empty())NativePlaybackError="Could not refresh the video stream. Try again later.";
            }
            return false;
        }
        if(refreshing){
            for(const auto& track:selection.fileTracks){
                if(int(track.format.id)==preferredItag){selectFileTrack(selection,track);break;}
            }
            if(selection.metadata.id!=videoId || !selection.liveUrl.empty() || selection.vodSegments.sabr.itag ||
               selection.videoUrl.empty() || selection.videoUrl==rejectedUrl){
                log("youtube_direct_refresh result=no_replacement");
                NativePlaybackError="YouTube did not provide a new video stream. Try again later.";
                return false;
            }
            log("youtube_direct_refresh result=replaced itag=%d previous_itag=%d",selection.videoItag,preferredItag);
            rejectedUrl.clear();
        }
        entries[slot]=selection;ready[slot]=true;return true;
    }
};
}
