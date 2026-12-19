#pragma once
#include "next_video_preparation.h"
#include "live_channel_artwork.h"
#include "startup_sponsor_request.h"
namespace pstube_native {
inline void publishChannelArtwork(DecoderApi& api,const std::string& body,bool cached,Log log){
    constexpr unsigned edge=128;
    auto storage=std::make_shared<DirectVideoRangeCache>(api,log);
    if(storage->open(edge*edge*sizeof(uint32_t))){
        NativeChannelImage=decodeNativeJpeg(body.data(),body.size(),log,static_cast<uint32_t*>(storage->memory.address),
            edge*edge,storage,{},edge,edge);
        // The playback thread must never wait on a thumbnail cache write.
        // Browsing workers still populate the disk cache.
    }
    log("native_channel_avatar ready=%d cached=%d",bool(NativeChannelImage),cached);
}
inline bool cachePreviewSheet(DecoderApi& api,Log log,const probe::SeekStoryboard& board,
                              const std::string& url,const std::string& bytes){
    if(bytes.empty() || !board.valid())return false;
    const unsigned width=board.width*board.columns,height=board.height*board.rows;
    const size_t words=size_t(width)*height;
    if(!words || words>1024u*768)return false;
    return NativePreviewImages.load(url,[&](){
        auto storage=std::make_shared<DirectVideoRangeCache>(api,log);
        if(!storage->open((words*4+0x3fff)&~size_t(0x3fff)))return std::shared_ptr<smarttube::Image>{};
        return decodeNativeJpeg(bytes.data(),bytes.size(),log,static_cast<uint32_t*>(storage->memory.address),
                                words,storage,{},width,height,false,100,true);
    });
}
inline void prepareNativeServices(DecoderApi& api,const YouTubeSelection& source,Log log,int64_t position,NextVideoPreparation* preparation){
    const bool newVideo=NativeServiceVideoId!=source.metadata.id;
    if(newVideo){NativeServiceVideoId=source.metadata.id;NativePreparedStoryboard={};NativePreviewImages.clear();NativePreviewSheetUrl.clear();NativePreviewSheetBody.clear();NativeSponsorSegments.clear();NativeSponsorMarkers.clear();NativeSponsorLastEnd=-1;NativeServiceMetadataTried=false;NativeSponsorFetched=false;}
    StartupGetRequest sponsor(log),preview(log);
    const bool getSponsor=source.liveUrl.empty() && NativeSponsorEnabled && NativeSponsorCategories && !NativeSponsorFetched;
    if(getSponsor){
        NativeSponsorFetched=true;
        sponsor.start(source.metadata.id,NativeSponsorCategories);
    }
    smarttube::PlayerFeatures details;
    bool prepared=!NativeNextFetched && preparation && preparation->take(source.metadata.id,NativeAccessToken,details);
    auto board=NativePreparedStoryboard.valid()?NativePreparedStoryboard:probe::SeekStoryboard::parse(NativeStoryboardSpec,1024,768,std::max<int64_t>(0,source.durationUs/1000));
    std::string previewUrl;
    if(newVideo && source.liveUrl.empty() && board.valid() && !NativeNextFetched && !prepared){
        previewUrl=board.at(double(std::max<int64_t>(0,position))/1000000).url;
        if(!previewUrl.empty())preview.preview(previewUrl);
    }
    if(!NativeNextFetched){
        NativeNextFetched=true;
        if(prepared || fetchVideoDetails(source.metadata.id,NativeAccessToken,log,details)){
            if(!details.chapters.empty())NativeFeatures.chapters=details.chapters;if(!details.channelName.empty())NativeFeatures.channelName=details.channelName;if(!details.channelId.empty())NativeFeatures.channelId=details.channelId;if(!details.channelIcon.empty())NativeFeatures.channelIcon=details.channelIcon;if(!details.views.empty())NativeFeatures.views=details.views;if(!details.published.empty())NativeFeatures.published=details.published;NativeFeatures.likes=details.likes;NativeFeatures.dislikes=details.dislikes;NativeFeatures.subscribers=details.subscribers;NativeFeatures.reaction=details.reaction;NativeFeatures.subscribed=details.subscribed;NativeFeatures.commentsToken=details.commentsToken;NativeFeatures.chatToken=details.chatToken;}
        log("native_player_details likes=%d dislikes=%d views=%d published=%d channel=%d captions=%zu",!NativeFeatures.likes.empty(),!NativeFeatures.dislikes.empty(),!NativeFeatures.views.empty(),!NativeFeatures.published.empty(),!NativeFeatures.channelId.empty(),NativeFeatures.tracks.size());
        if(!smarttube::channelPhotoUrl(NativeFeatures.channelIcon)){
            auto known=NativeDirectoryPhotos.find(NativeFeatures.channelId);
            if(known!=NativeDirectoryPhotos.end())NativeFeatures.channelIcon=known->second;
        }
    }
    if(NativeFeatures.chapters.empty())NativeFeatures.chapters=smarttube::descriptionChapters(source.description);log("native_chapters loaded=%zu",NativeFeatures.chapters.size());
    NativeFeatures.apply(NativeLastVideoInfo);
    // The playback controls poll artwork and missing community counts after start.
    if(NativeCommunityMetrics && source.liveUrl.empty()){
        if(NativeFeatures.likes.empty())NativeFeatures.likes=NativeLastVideoInfo.likes;
        if(NativeFeatures.dislikes.empty())NativeFeatures.dislikes=NativeLastVideoInfo.dislikes;
        if(NativeFeatures.views.empty())NativeFeatures.views=NativeLastVideoInfo.views;
    }
    if(!source.liveUrl.empty())return;
    if(!board.valid() && !NativeServiceMetadataTried){NativeServiceMetadataTried=true;
        for(unsigned attempt=0;attempt<2 && !board.valid();++attempt){smarttube::Request request=smarttube::videoInfoRequest(source.metadata.id,
                !attempt?smarttube::WebSafari:smarttube::Tv,{},{},!attempt?std::string():NativeAccessToken);
            std::string body;smarttube::Json json;std::string error;if(ytFetch(request,body,log,nullptr,4u*1024*1024,nullptr,nullptr,4) && smarttube::parseJson(body,json,error))if(auto* boards=json.get("storyboards"))if(auto* item=boards->get("playerStoryboardSpecRenderer")){auto spec=item->string("spec");board=probe::SeekStoryboard::parse(spec,1024,768,std::max<int64_t>(0,source.durationUs/1000));if(board.valid())NativeStoryboardSpec=spec;}}
    }
    if(board.valid())NativePreparedStoryboard=board;
    // Warm just the opening sheet. A seek or quality restart must never wait
    // for a missing optional preview. The seek dialog services those misses.
    if(newVideo && board.valid()){
        auto frame=board.at(double(std::max<int64_t>(0,position))/1000000);
        if(!frame.url.empty()){
            if(previewUrl.empty())preview.preview(frame.url);
            preview.finish();
            bool cached=preview.ok && cachePreviewSheet(api,log,board,frame.url,preview.body);
            log("native_seek_preload level=%u cell_width=%u sheet_cached=%d sheets=%zu bytes=%zu before_decoder=1",
                board.level,board.width,cached,NativePreviewImages.size(),preview.body.size());
        }
    }
    if(getSponsor){
        sponsor.finish();
        smarttube::Json json;
        std::string error;
        if(sponsor.ok && smarttube::parseJson(sponsor.body,json,error)){
            const double duration=double(source.durationUs)/1000000;
            NativeSponsorSegments=probe::sponsorSkips(json,NativeSponsorCategories,NativeSponsorMinimum,duration);
            NativeSponsorMarkers=probe::sponsorSkips(json,NativeSponsorCategories,NativeSponsorMinimum,duration,false);
        }
        log("native_sponsorblock loaded=%zu enabled=1",NativeSponsorSegments.size());
    }
}
}
