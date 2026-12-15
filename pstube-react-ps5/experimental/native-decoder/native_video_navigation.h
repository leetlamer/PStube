#pragma once
#include "../../src/shared/core.h"
#include <cstdint>

namespace pstube_native {
enum class VideoNavigationAction { Unavailable, Restart, ChangeVideo };
inline unsigned posterSecondsRemaining(uint64_t elapsedUs){
    return elapsedUs>=5000000?0:5-unsigned(elapsedUs/1000000);
}

class NativeVideoNavigation {
    size_t previous=SIZE_MAX,next=SIZE_MAX;
public:
    size_t destination=SIZE_MAX;

    void selectListPosition(const std::vector<smarttube::Video>& videos,size_t selected){
        previous=next=destination=SIZE_MAX;
        if(selected>=videos.size())return;
        auto playable=[](const smarttube::Video& item){
            return item.browseId.empty() && item.id.size()==11 &&
                item.id.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_-")==std::string::npos;
        };
        for(size_t i=selected;i>0;--i)if(playable(videos[i-1])){previous=i-1;break;}
        for(size_t i=selected+1;i<videos.size();++i)if(playable(videos[i])){next=i;break;}
    }

    size_t nextAfterPlayback(size_t current,bool completed,unsigned endMode)const{
        if(destination!=SIZE_MAX)return destination;
        if(!completed || endMode==2)return SIZE_MAX;
        return endMode==1?current:next;
    }

    VideoNavigationAction press(bool back,bool live,int64_t positionUs,bool afterRestart){
        if(back && !live && positionUs>0 && !afterRestart)return VideoNavigationAction::Restart;
        destination=back?previous:next;
        return destination==SIZE_MAX?VideoNavigationAction::Unavailable:VideoNavigationAction::ChangeVideo;
    }
};
}
