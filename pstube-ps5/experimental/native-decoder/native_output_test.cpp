#include "native_output.h"
#include "parallel_preview.h"
#include "../../src/parallel_tiler.h"
#include <cassert>
#include <vector>
#include <cstdio>
using namespace pstube_native;
int main(){assert(nativeOutputSize(1080,3840,2160,2560).height==1440);assert(nativeOutputSize(1600,3840,2160,3840).height==2160);assert(nativeOutputSize(1080,3840,2160).height==1080);assert(nativeOutputSize(1440,3840,2160).height==1440);assert(nativeOutputSize(2160,3840,2160).height==2160);assert(nativeOutputSize(2160,2560,1440).height==1440);assert(nativeOutputSize(2160,1920,1080).height==1080);
for(unsigned height:{1440u,2160u}){unsigned width=height==1440?2560:3840;size_t words=size_t(width)*height;assert(tiledWords(width,height)*4<=32u*1024*1024);std::vector<uint32_t> source(words),ui(1920u*1080),tiled(tiledWords(width,height),0);for(size_t i=0;i<words;++i)source[i]=0xff000000u|unsigned(i);
ParallelTiler tiler;assert(tiler.start(256*1024,2) && tiler.workerCount()==2);tiler.frame(source.data(),tiled.data(),width,height);for(unsigned y=0;y<height;++y)for(unsigned x=0;x<width;++x)assert(tiled[PS5_TilePixel(x,y,width)]==source[size_t(y)*width+x]);
nativeOutputSample(source.data(),width,height,ui.data());auto before=tiled;std::vector<uint32_t> expanded(words);nativeOutputSample(source.data(),width,height,ui.data());nativeOutputExpandUi(ui.data(),width,height,expanded.data());for(unsigned y=0;y<height;++y)for(unsigned x=0;x<width;++x)assert(expanded[size_t(y)*width+x]==ui[size_t(uint64_t(y)*1080/height)*1920+uint64_t(x)*1920/width]);nativeOutputOverlay(source.data(),width,height,ui.data(),tiled.data());assert(tiled==before);
const unsigned ux=100,uy=200;ui[size_t(uy)*1920+ux]=0x12345678;nativeOutputOverlay(source.data(),width,height,ui.data(),tiled.data());unsigned changed=0;for(unsigned y=0;y<height;++y)for(unsigned x=0;x<width;++x){bool patch=uint64_t(x)*1920/width==ux && uint64_t(y)*1080/height==uy;assert(tiled[PS5_TilePixel(x,y,width)]==(patch?0x12345678:source[size_t(y)*width+x]));if(patch)++changed;}assert(changed);
// Dense overlay exercises paired writes across every tile/row boundary.
nativeOutputSample(source.data(),width,height,ui.data());auto expected=before;for(unsigned y=0;y<1080;++y)for(unsigned x=0;x<1920;++x){if((x+y)%7)continue;uint32_t color=0xff112233u^unsigned(x*31+y);ui[size_t(y)*1920+x]=color;unsigned x0=(uint64_t(x)*width+1919)/1920,x1=(uint64_t(x+1)*width+1919)/1920,y0=(uint64_t(y)*height+1079)/1080,y1=(uint64_t(y+1)*height+1079)/1080;for(unsigned yy=y0;yy<y1;++yy)for(unsigned xx=x0;xx<x1;++xx)expected[PS5_TilePixel(xx,yy,width)]=color;}tiled=before;nativeOutputOverlay(source.data(),width,height,ui.data(),tiled.data());assert(tiled==expected);
if(width==3840){
    std::vector<uint32_t> cache(1920*662);
    for(bool hdr:{false,true}){
        // Change the center picture every refresh to catch stale cached video.
        tiled.assign(tiled.size(),0);
        tiler.rows(source.data(),tiled.data(),width,236,1560,2480);
        assert(nativeTransportBands(ui.data(),cache.data(),tiled.data(),hdr,false)==418);
        assert(nativeOpaqueRegion(ui.data(),cache.data()+418*1920,tiled.data(),hdr,false,1240,118,680,662)==662);
        for(unsigned y=0;y<height;++y)for(unsigned x=0;x<width;++x){
            bool opaque=y<236 || y>=1560 || x>=2480;
            uint32_t pixel=opaque?ui[size_t(y/2)*1920+x/2]:source[size_t(y)*width+x];
            assert(tiled[PS5_TilePixel(x,y,width)]==(opaque && hdr?hdrUiPixel(pixel):pixel));
        }
        assert(nativeTransportBands(ui.data(),cache.data(),tiled.data(),hdr,true)==0);
        ui[27*1920+8]^=0x5020;
        assert(nativeTransportBands(ui.data(),cache.data(),tiled.data(),hdr,true)==1);
        assert(nativeOpaqueRegion(ui.data(),cache.data()+418*1920,tiled.data(),hdr,true,1240,118,680,662)==0);
    }
}
// A refresh starts from the clean frame: the previous UI patch disappears.
tiler.frame(source.data(),tiled.data(),width,height);assert(tiled==before);tiler.close();
// Native conversion must retain per-pixel high-frequency source detail.
std::vector<uint8_t> nv12(words*3/2,128);for(unsigned y=0;y<height;++y)for(unsigned x=0;x<width;++x)nv12[size_t(y)*width+x]=x%2?235:16;
ParallelPreview converter;assert(converter.start());assert(converter.frame(nv12.data(),nv12.size(),width,height,width,source.data(),words,width,height,false));for(unsigned x=0;x<width;++x)assert(source[x]==previewRgb(x%2?235:16,128,128));converter.close();}
puts("PASS: native 1440p/2160p pixel detail, full-frame tile addressing, bounded buffer sizes, display fallback, UI overlay and clean redraw");}
