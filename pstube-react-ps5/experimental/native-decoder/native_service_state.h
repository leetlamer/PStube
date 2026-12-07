#pragma once
#include "native_buffer_policy.h"
#include "native_comments.h"
#include "../../src/content_services.h"
#include <map>
#include "../../src/player_features.h"
#include "../../src/seek_preview.h"
#include "../../src/shared/app_ui.h"
namespace pstube_native {
inline unsigned NativeEndMode=0;
inline bool NativeHdrEnabled=true,NativeHdrChanged=false;
inline unsigned NativeSidePanel=0,NativePanelScroll=0;inline std::string NativeVideoDescription;inline unsigned NativeAudioBufferedMs=0;inline uint64_t NativeAudioUnderruns=0;
inline smarttube::PlayerFeatures NativeFeatures;inline std::string NativeFeaturesVideoId,NativeFeatureStatus,NativeOpenChannel;
inline bool NativeCommunityMetrics=true,NativeFpsCorrection=true;inline bool NativeLiveVp9=false,NativeLiveHevc=false;
inline smarttube::PlaybackScreen NativeLiveScreen;
inline unsigned NativeLiveRequestedCeiling=0,NativeLiveOfferedHeight=0,NativeLivePlaylistHeight=0,NativeLiveVerificationHeight=0,NativeLiveOfferStatus=0;
inline bool NativeLiveMode=false;inline bool NativeNextFetched=false;inline unsigned NativeFeatureDestination=0;
inline std::shared_ptr<smarttube::Image> NativeChannelImage;
inline std::map<std::string,std::string> NativeDirectoryPhotos;
inline std::vector<smarttube::CaptionCue> NativeCaptions;inline int NativeCaptionIndex=-1;
inline bool (*NativeReadMenu)(void*,uint32_t&)=nullptr;inline void* NativeReadMenuContext=nullptr;
inline bool NativeFeatureUiDirty=false;inline uint64_t NativeToastUntil=0;inline void* NativeAsyncContext=nullptr;inline bool (*NativeQueuePlaybackAction)(void*,unsigned)=nullptr;inline void (*NativePollPlaybackActions)(void*)=nullptr;
inline void* NativeFeatureContext=nullptr;inline int (*NativeFeatureHandler)(void*,unsigned)=nullptr;
inline std::map<std::string,smarttube::Video> NativeCardMetadata;
inline void nativeApplyCardMetadata(const smarttube::Video& source,smarttube::Video& target){if(!source.channel.empty() && source.channel!="Channel")target.channel=source.channel;if(!source.views.empty())target.views=source.views;if(!source.published.empty())target.published=source.published;if(!source.likes.empty())target.likes=source.likes;if(!source.dislikes.empty())target.dislikes=source.dislikes;if(!source.subscribers.empty())target.subscribers=source.subscribers;}
inline std::map<std::string,std::string> NativeBrandingTitles;
inline probe::SeekStoryboard NativePreparedStoryboard;
inline std::map<std::string,std::shared_ptr<smarttube::Image>> NativePreviewImages;
inline std::vector<probe::MuteRange> NativeSponsorSegments,NativeSponsorMarkers;
inline bool NativeServiceMetadataTried=false,NativeSponsorFetched=false;
inline bool NativeSponsorEnabled=false,NativeSponsorNotices=true;
inline unsigned NativeSponsorCategories=1,NativeSponsorMinimum=0;
inline double NativeSponsorLastEnd=-1;
inline std::string NativeServiceVideoId,NativePreviewSheetUrl,NativePreviewSheetBody;
inline int nativeSponsorAction(int64_t position,int64_t duration,int64_t& target){
    if(!NativeSponsorEnabled || position<0 || duration<=0)return 0;
    double now=double(position)/1000000;
    for(const auto& range:NativeSponsorSegments)if(now>=range.start && now<range.end && range.end!=NativeSponsorLastEnd && range.end<=double(duration)/1000000){
        target=std::min<int64_t>(duration-500000,int64_t(range.end*1000000)+100000);if(target<=position)return 0;NativeSponsorLastEnd=range.end;return 2;}
    return 0;
}
}
