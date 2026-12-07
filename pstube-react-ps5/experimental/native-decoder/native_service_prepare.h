#pragma once
#include "feature_stream.h"
#include "live_channel_artwork.h"
namespace pstube_native {
inline void publishChannelArtwork(DecoderApi& api,const std::string& url,const std::string& body,bool cached,Log log){
    constexpr unsigned edge=128;
    auto storage=std::make_shared<DirectVideoRangeCache>(api,log);
    if(storage->open(edge*edge*sizeof(uint32_t))){
        NativeChannelImage=decodeNativeJpeg(body.data(),body.size(),log,static_cast<uint32_t*>(storage->memory.address),
            edge*edge,storage,{},edge,edge);
        if(NativeChannelImage && !cached)nativeWriteIcon(url,body.data(),body.size());
    }
    log("native_channel_avatar ready=%d cached=%d",bool(NativeChannelImage),cached);
}
inline void prepareNativeServices(DecoderApi& api,const YouTubeSelection& source,Log log,int64_t position){
    if(NativeServiceVideoId!=source.metadata.id){NativeServiceVideoId=source.metadata.id;NativePreparedStoryboard={};NativePreviewImages.clear();NativePreviewSheetUrl.clear();NativePreviewSheetBody.clear();NativeSponsorSegments.clear();NativeSponsorMarkers.clear();NativeSponsorLastEnd=-1;NativeServiceMetadataTried=false;NativeSponsorFetched=false;}
    if(!NativeNextFetched){NativeNextFetched=true;auto request=smarttube::featureRequest("next","\"videoId\":"+smarttube::quoteJson(source.metadata.id),NativeAccessToken.empty()?"":"Bearer "+NativeAccessToken);request.userAgent=smarttube::tvUserAgent(0);FeatureStream parser;std::string unused;
        if(ytFetch(request,unused,log,nullptr,FeatureStream::WireLimit,FeatureStream::write,&parser,5) && parser.finish()){auto details=parser.features;if(!details.chapters.empty())NativeFeatures.chapters=details.chapters;if(!details.channelName.empty())NativeFeatures.channelName=details.channelName;if(!details.channelId.empty())NativeFeatures.channelId=details.channelId;if(!details.channelIcon.empty())NativeFeatures.channelIcon=details.channelIcon;if(!details.views.empty())NativeFeatures.views=details.views;if(!details.published.empty())NativeFeatures.published=details.published;NativeFeatures.likes=details.likes;NativeFeatures.dislikes=details.dislikes;NativeFeatures.subscribers=details.subscribers;NativeFeatures.reaction=details.reaction;NativeFeatures.subscribed=details.subscribed;NativeFeatures.commentsToken=details.commentsToken;NativeFeatures.chatToken=details.chatToken;}
        log("native_player_details likes=%d dislikes=%d views=%d published=%d channel=%d captions=%zu",!NativeFeatures.likes.empty(),!NativeFeatures.dislikes.empty(),!NativeFeatures.views.empty(),!NativeFeatures.published.empty(),!NativeFeatures.channelId.empty(),NativeFeatures.tracks.size());
        if(!smarttube::channelPhotoUrl(NativeFeatures.channelIcon)){
            auto known=NativeDirectoryPhotos.find(NativeFeatures.channelId);
            if(known!=NativeDirectoryPhotos.end())NativeFeatures.channelIcon=known->second;
        }
        if(source.liveUrl.empty()){
            auto url=channelArtworkUrl(NativeFeatures.channelIcon);
            if(!url.empty()){
                std::string bytes;
                bool cached=readChannelArtwork(url,bytes,log);
                if(!bytes.empty())publishChannelArtwork(api,url,bytes,cached,log);
            }
        }
    }
    if(NativeFeatures.chapters.empty())NativeFeatures.chapters=smarttube::descriptionChapters(source.description);log("native_chapters loaded=%zu",NativeFeatures.chapters.size());
    NativeFeatures.apply(NativeLastVideoInfo);if(NativeCommunityMetrics && source.liveUrl.empty()){nativeCommunityMetrics(NativeLastVideoInfo,log);if(NativeFeatures.likes.empty())NativeFeatures.likes=NativeLastVideoInfo.likes;if(NativeFeatures.dislikes.empty())NativeFeatures.dislikes=NativeLastVideoInfo.dislikes;if(NativeFeatures.views.empty())NativeFeatures.views=NativeLastVideoInfo.views;}
    if(!source.liveUrl.empty())return;
    auto board=NativePreparedStoryboard.valid()?NativePreparedStoryboard:probe::SeekStoryboard::parse(NativeStoryboardSpec,1024,768,std::max<int64_t>(0,source.durationUs/1000));
    if(!board.valid() && !NativeServiceMetadataTried){NativeServiceMetadataTried=true;
        for(unsigned attempt=0;attempt<2 && !board.valid();++attempt){smarttube::Request request=smarttube::playerRequest(source.metadata.id,attempt?"TVHTML5":"WEB",attempt?"7.20260901.15.00":"2.20260917.01.00");request.clientNumber=attempt?"7":"1";request.userAgent="Mozilla/5.0";if(attempt && !NativeAccessToken.empty())request.authorization="Bearer "+NativeAccessToken;
            std::string body;smarttube::Json json;std::string error;if(ytFetch(request,body,log,nullptr,4u*1024*1024,nullptr,nullptr,4) && smarttube::parseJson(body,json,error))if(auto* boards=json.get("storyboards"))if(auto* item=boards->get("playerStoryboardSpecRenderer")){auto spec=item->string("spec");board=probe::SeekStoryboard::parse(spec,1024,768,std::max<int64_t>(0,source.durationUs/1000));if(board.valid())NativeStoryboardSpec=spec;}}
    }
    if(board.valid())NativePreparedStoryboard=board;
    auto requestedFrame=board.at(double(std::max<int64_t>(0,position))/1000000);if(!NativePreviewImages.count(requestedFrame.url))NativePreviewImages.clear();
    for(unsigned ahead=0;board.valid() && ahead<1;++ahead){double seconds=double(std::max<int64_t>(0,position))/1000000+double(ahead)*board.columns*board.rows*board.interval/1000;auto frame=board.at(seconds);if(frame.url.empty() || NativePreviewImages.count(frame.url))continue;
        if(NativePreviewImages.size()>=4)break;smarttube::Request request;request.httpGet=true;request.url=frame.url;request.userAgent="PStube PS5";request.accept="image/jpeg";std::string body;
        bool downloaded=ytFetch(request,body,log,nullptr,524288,nullptr,nullptr,3);if(downloaded){unsigned width=board.width*board.columns,height=board.height*board.rows;auto storage=std::make_shared<DirectVideoRangeCache>(api,log);size_t words=size_t(width)*height;bool mapped=storage->open((words*4+0x3fff)&~size_t(0x3fff));auto image=mapped?decodeNativeJpeg(body.data(),body.size(),log,static_cast<uint32_t*>(storage->memory.address),words,storage,{},width,height,false,100,true):nullptr;if(image)NativePreviewImages[frame.url]=std::move(image);}
        log("native_seek_preload level=%u cell_width=%u sheet_cached=%d sheets=%zu bytes=%zu before_decoder=1",board.level,board.width,NativePreviewImages.count(frame.url)!=0,NativePreviewImages.size(),body.size());if(!downloaded)break;
    }
    if(NativeSponsorEnabled && NativeSponsorCategories && !NativeSponsorFetched){NativeSponsorFetched=true;
        smarttube::Request request;request.httpGet=true;request.url="https://sponsor.ajay.app/api/skipSegments?categories="+probe::sponsorQuery(NativeSponsorCategories)+"&actionTypes=%5B%22skip%22%5D&videoID="+source.metadata.id;request.userAgent="PStube PS5";std::string body;smarttube::Json json;std::string error;
        if(ytFetch(request,body,log,nullptr,262144,nullptr,nullptr,4) && smarttube::parseJson(body,json,error)){NativeSponsorSegments=probe::sponsorSkips(json,NativeSponsorCategories,NativeSponsorMinimum,double(source.durationUs)/1000000);NativeSponsorMarkers=probe::sponsorSkips(json,NativeSponsorCategories,NativeSponsorMinimum,double(source.durationUs)/1000000,false);}log("native_sponsorblock loaded=%zu enabled=1",NativeSponsorSegments.size());}
}
}
