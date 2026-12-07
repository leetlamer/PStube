#pragma once
#include "../../src/shared/app_ui.h"
#include <array>
#include <cstring>
namespace pstube_native {
// Rasterize the bundled UI typeface before the decoder opens. Playback can then
// update counters and buttons without allocating font objects on the video thread.
class TransportFont {
    static constexpr int Cell=32;
    struct Glyph { unsigned char advance=0;std::array<unsigned char,Cell*Cell> alpha{}; };
    std::array<Glyph,95> ascii{};
    bool ready=false;
public:
    void prepare(smarttube::Canvas& canvas){
        if(ready)return;
        std::array<uint32_t,Cell*Cell> pixels{};
        canvas.surface({pixels.data(),Cell,Cell,Cell});
        for(unsigned c=32;c<127;++c){
            auto& glyph=ascii[c-32];pixels.fill(0xff000000);
            canvas.text(std::string(1,char(c)),0,0,22,0xffffffff,Cell);
            glyph.advance=std::clamp(canvas.glyphAdvance(c,22),1,Cell);
            for(size_t i=0;i<pixels.size();++i)glyph.alpha[i]=pixels[i]&255;
        }
        ready=true;
    }
    void draw(uint32_t* pixels,int x,int y,const char* text,int limit,int pitch)const{
        int right=x+limit;
        for(;*text;++text){
            unsigned c=static_cast<unsigned char>(*text);
            if(c<32 || c>126)continue;
            const auto& glyph=ascii[c-32];
            if(glyph.advance>right-x)break;
            for(int row=0;row<Cell;++row)for(int col=0;col<std::min(Cell,right-x);++col){
                unsigned alpha=glyph.alpha[row*Cell+col];if(!alpha)continue;
                auto& dst=pixels[(y+row)*pitch+x+col];uint32_t value=0xff000000;
                for(unsigned shift:{0u,8u,16u}){unsigned bg=(dst>>shift)&255;value|=(bg+(255-bg)*alpha/255)<<shift;}
                dst=value;
            }
            x+=glyph.advance;
        }
    }
};
}
