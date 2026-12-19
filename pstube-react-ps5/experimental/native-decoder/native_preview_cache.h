#pragma once
#include "../../src/seek_preview.h"
#include "../../src/shared/app_ui.h"
#include <memory>

namespace pstube_native {
// Playback-thread only. Oldest first, at most four decoded sheets including
// the one being decoded. Keep the existing direct-memory ceiling on misses.
class PreviewCache {
    struct Entry {std::string url;std::shared_ptr<smarttube::Image> image;};
    std::vector<Entry> sheets;
public:
    void clear(){sheets.clear();}
    size_t size() const{return sheets.size();}
    bool contains(const std::string& url) const{
        for(auto& sheet:sheets)if(sheet.url==url)return true;
        return false;
    }
    const smarttube::Image* use(const std::string& url){
        for(auto it=sheets.begin();it!=sheets.end();++it){
            if(it->url!=url)continue;
            std::rotate(it,it+1,sheets.end());
            return sheets.back().image.get();
        }
        return nullptr;
    }
    template<class Decode> bool load(const std::string& url,Decode decode){
        if(url.empty())return false;
        if(use(url))return true;
        if(sheets.size()>=4)sheets.erase(sheets.begin());
        auto image=decode();
        if(!image)return false;
        sheets.push_back({url,std::move(image)});
        return true;
    }
};

inline std::string adjacentPreview(const probe::SeekStoryboard& board,const probe::SeekPreviewFrame& frame,
                                   bool forward,int64_t durationUs){
    if(!board.valid() || frame.url.empty())return {};
    const uint64_t cells=uint64_t(board.columns)*board.rows;
    const uint64_t first=frame.index/cells*cells;
    if(!forward && !first)return {};
    const uint64_t index=forward?first+cells:first-cells;
    const uint64_t ms=index*board.interval;
    if((board.count && index>=board.count) || (!board.count && durationUs<=0) ||
       (durationUs>0 && ms*1000>=uint64_t(durationUs)))return {};
    auto other=board.at((double(ms)+0.5)/1000);
    return other.url==frame.url?std::string{}:other.url;
}
}
