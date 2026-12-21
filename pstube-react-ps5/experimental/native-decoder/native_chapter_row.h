#pragma once
#include "../../src/shared/app_ui.h"
#include "../../src/video_chapters.h"
#include "native_ui_pixels.h"

namespace pstube_native {
// Keep the label below the playhead (last row 887) and above the buttons
// (first row 914). Use the same 1920x1080 control surface at every resolution.
class NativeChapterRow {
    static constexpr int Left=60,Right=1860,Top=888,Bottom=914;
    static constexpr int CountSize=22,TitleSize=25,Baseline=907;
    struct Label {
        int64_t startUs;
        std::string count,title;
    };
    std::vector<Label> labels;
    int divider=0;
    size_t cached=0;

    size_t current(int64_t position)const{
        auto after=std::upper_bound(labels.begin(),labels.end(),position,
            [](int64_t time,const Label& label){return time<label.startUs;});
        return size_t(after-labels.begin());
    }
    void paint(smarttube::Canvas& canvas,size_t number)const{
        canvas.rect(Left,Top,Right-Left,Bottom-Top,0xff080f18);
        if(!number)return;
        const auto& label=labels[number-1];
        if(label.title.empty())return;
        canvas.clip({Left,Top,Right-Left,Bottom-Top});
        canvas.text(label.count,Left,Baseline-CountSize,CountSize,0xff78beff,divider-Left);
        canvas.rect(divider,892,2,17,0xff40576e);
        canvas.text(label.title,divider+16,Baseline-TitleSize,TitleSize,0xffeef6ff,Right-divider-16);
        canvas.clip({0,0,1920,1080});
    }
public:
    // Measure and warm the bundled typeface before opening the decoder.
    void prepare(smarttube::Canvas& canvas,const std::vector<smarttube::VideoChapter>& chapters){
        labels.clear();
        cached=0;
        if(chapters.empty())return;
        labels.reserve(chapters.size());
        const auto total=std::to_string(chapters.size());
        divider=Left;
        for(const auto& chapter:chapters){
            auto count="Chapter "+std::to_string(labels.size()+1)+" of "+total;
            int width=0;
            for(unsigned char ch:count)width+=canvas.glyphAdvance(ch,CountSize);
            divider=std::max(divider,Left+width+16);
            labels.push_back({chapter.startUs,std::move(count),{}});
        }
        for(size_t i=0;i<labels.size();++i)
            labels[i].title=smarttube::playbackChapterTitle(canvas,chapters[i].title,TitleSize,Right-divider-16);
    }
    void draw(smarttube::Canvas& canvas,int64_t position)const{
        if(!labels.empty())paint(canvas,current(position));
    }
    // The existing UI bitmap holds the last label in native pixel order.
    // Repaint just these rows on a boundary crossing or seek.
    bool update(smarttube::Canvas& canvas,uint32_t* bitmap,uint32_t* frame,int64_t position){
        const size_t number=current(position);
        if(number==cached)return false;
        canvas.surface({bitmap,1920,1080,1920});
        paint(canvas,number);
        // The margins are already in native order. Only convert fresh pixels.
        for(int y=Top;y<Bottom;++y){
            auto* row=bitmap+size_t(y)*1920;
            for(int x=Left;x<Right;++x)row[x]=nativeUiPixel(row[x]);
        }
        canvas.surface({frame,1920,1080,1920});
        cached=number;
        return true;
    }
};
}
