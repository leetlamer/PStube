#pragma once
#include "catalog_shelves.h"
#include <algorithm>
#include <cstdlib>
namespace smarttube {
struct VideoChapter {int64_t startUs=0;std::string title;};
inline int64_t chapterNumber(const Json* node){if(!node || node->text.empty() || node->text.size()>12 || node->text.find_first_not_of("0123456789")!=std::string::npos)return -1;return strtoll(node->text.c_str(),nullptr,10);}
inline void addVideoChapter(std::vector<VideoChapter>& chapters,int64_t milliseconds,const std::string& title){
    if(milliseconds<0 || milliseconds>43200000 || title.empty() || chapters.size()>=256)return;
    for(const auto& chapter:chapters)if(chapter.startUs==milliseconds*1000)return;
    chapters.push_back({milliseconds*1000,title.substr(0,256)});std::sort(chapters.begin(),chapters.end(),[](const auto& a,const auto& b){return a.startUs<b.startUs;});
}
inline void parseVideoChapters(const Json& node,std::vector<VideoChapter>& out,unsigned depth=0){
    if(depth>48 || out.size()>=256)return;
    if(auto* chapter=node.get("chapterRenderer"))addVideoChapter(out,chapterNumber(chapter->get("timeRangeStartMillis")),nodeText(chapter->get("title")));
    if(auto* chapter=node.get("macroMarkersListItemRenderer")){const Json* tap=chapter->get("onTap");const Json* endpoint=tap?tap->get("watchEndpoint"):nullptr;int64_t seconds=chapterNumber(endpoint?endpoint->get("startTimeSeconds"):nullptr);if(seconds>=0 && seconds<=43200)addVideoChapter(out,seconds*1000,nodeText(chapter->get("title")));}
    if(auto* start=node.get("startMillis"))addVideoChapter(out,chapterNumber(start),nodeText(node.get("title")));
    for(const auto& child:node.children)parseVideoChapters(child,out,depth+1);
}
inline std::vector<VideoChapter> descriptionChapters(const std::string& description){
    std::vector<VideoChapter> out;size_t at=0;
    while(at<description.size() && at<32768){size_t end=description.find('\n',at);auto line=description.substr(at,end==std::string::npos?end:end-at);if(line.size()>512)line.resize(512);size_t blank=line.find_first_of(" \t");
        if(blank!=std::string::npos && blank>=4 && blank<=8){auto stamp=line.substr(0,blank);unsigned fields=1;int64_t seconds=0,part=0;bool valid=true;for(char c:stamp){if(c==':'){if(part>=60 && fields>1)valid=false;seconds=seconds*60+part;part=0;++fields;}else if(c>='0' && c<='9')part=part*10+c-'0';else valid=false;}if(part>=60)valid=false;seconds=seconds*60+part;auto start=line.find_first_not_of(" \t-",blank);if(valid && fields>=2 && fields<=3 && start!=std::string::npos && (out.empty() || seconds*1000000>out.back().startUs))addVideoChapter(out,seconds*1000,line.substr(start));}
        if(end==std::string::npos)break;at=end+1;
    }
    if(out.size()<3 || out.front().startUs!=0)out.clear();return out;
}
inline std::string videoChapterAt(const std::vector<VideoChapter>& chapters,int64_t position){std::string title;for(const auto& chapter:chapters){if(chapter.startUs>position)break;title=chapter.title;}return title;}
}
