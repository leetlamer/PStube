#include "../experimental/native-decoder/nv12_preview.h"
#include <cassert>
#include <cstdio>
#include <random>
#include <vector>

int main(){
    using namespace pstube_native;
    constexpr unsigned width=2560,height=1440,ow=3840,oh=2160;
    constexpr size_t pixels=ow*oh;
    std::mt19937 random(23);
    std::vector<uint32_t> out(pixels+2),expected(pixels);
    for(unsigned stride:{2560u,2688u,3072u}){
        std::vector<uint8_t> src(stride*height*3/2);
        for(auto& v:src)v=random()&255;
        for(unsigned y=0;y<oh;++y){
            const unsigned sy=y*height/oh;
            const auto* uv=src.data()+stride*(height+sy/2);
            for(unsigned x=0;x<ow;++x){
                const unsigned sx=x*width/ow;
                expected[y*ow+x]=previewRgb(src[sy*stride+sx],uv[sx&~1u],uv[sx|1u]);
            }
        }
        for(unsigned split:{1u,1079u,1080u,1081u,2159u}){
            std::fill(out.begin(),out.end(),0);
            // The lower worker must also be correct when it runs first.
            assert(previewNv12(src.data(),src.size(),width,height,stride,out.data()+1,pixels,ow,oh,split,oh));
            assert(out[split*ow]==0);
            assert(previewNv12(src.data(),src.size(),width,height,stride,out.data()+1,pixels,ow,oh,0,split));
            assert(!out.front() && !out.back());
            assert(std::equal(expected.begin(),expected.end(),out.begin()+1));
        }
        assert(!previewNv12(src.data(),src.size()-1,width,height,stride,out.data()+1,pixels,ow,oh));
        assert(!previewNv12(src.data(),src.size(),width,height,stride,out.data()+1,pixels-1,ow,oh));
    }
    puts("PASS: 1440p SDR to UHD, 15 full-frame comparisons including split rows and padded input");
}
