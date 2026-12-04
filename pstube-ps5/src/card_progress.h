#pragma once
#include "shared/app_state.h"
namespace smarttube {
inline unsigned cardDurationMs(const std::string& label){
    if(label.empty() || label.size()>11)return 0;uint64_t seconds=0,part=0;unsigned digits=0,colons=0;
    for(char c:label){if(c>='0' && c<='9'){part=part*10+unsigned(c-'0');if(++digits>3)return 0;}else if(c==':' && digits && colons<2){seconds=seconds*60+part;part=0;digits=0;++colons;}else return 0;}
    if(!colons || !digits || part>=60)return 0;seconds=seconds*60+part;return seconds && seconds<=604800?unsigned(seconds*1000):0;
}
inline unsigned cardProgressPercent(const Video& item,const Library* library){
    if(item.badge=="LIVE" || item.badge=="Live" || item.badge=="LIVE NOW")return 0;
    if(library)for(const auto& saved:library->history)if(saved.id==item.id){unsigned duration=cardDurationMs(item.badge);if(!duration)duration=cardDurationMs(saved.badge);if(duration)return unsigned(std::min<uint64_t>(100,uint64_t(saved.resumeMs)*100/duration));break;}
    return std::min(100u,item.watchedPercent);
}
inline void prependCurrentLive(std::vector<Video>& videos,const std::vector<Video>& home){
    std::vector<Video> live;for(const auto& item:home)if(item.badge=="LIVE" || item.badge=="Live" || item.badge=="LIVE NOW"){bool duplicate=false;for(const auto& prior:live)if(prior.id==item.id)duplicate=true;if(!duplicate)live.push_back(item);}
    for(const auto& item:videos){bool duplicate=false;for(const auto& prior:live)if(prior.id==item.id)duplicate=true;if(!duplicate && live.size()<1000)live.push_back(item);}videos=std::move(live);
}
}
