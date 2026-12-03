#include "parallel_preview.h"
#include <vector>
#include <assert.h>
#include <stdio.h>
using namespace pstube_native;
int main(){
    {std::vector<uint8_t> src(8*4*3/2,128);for(unsigned y=0;y<4;++y)for(unsigned x=0;x<4;++x)src[y*8+x]=x<2?16:235;
     std::vector<uint32_t> out(11,0x12345678);assert(previewNv12Filtered(src.data(),src.size(),4,4,8,out.data()+1,9,3,3));
     for(unsigned y=0;y<3;++y){assert(out[1+y*3]==previewRgb(16,128,128));assert(out[2+y*3]==previewRgb(126,128,128));assert(out[3+y*3]==previewRgb(235,128,128));}
     assert(out.front()==0x12345678 && out.back()==0x12345678);
     assert(!previewNv12Filtered(src.data(),src.size()-1,4,4,8,out.data()+1,9,3,3));assert(!previewNv12Filtered(src.data(),src.size(),4,4,8,out.data()+1,8,3,3));assert(!previewNv12Filtered(src.data(),src.size(),4,4,8,out.data()+1,9,3,3,2,4));
    }
    {std::vector<uint8_t> source(18*32*3/2,128);std::fill(source.begin(),source.begin()+18*32,235);std::vector<uint32_t> out(64*36);for(bool filtered:{false,true}){assert(filtered?previewNv12Filtered(source.data(),source.size(),18,32,18,out.data(),out.size(),64,36):previewNv12(source.data(),source.size(),18,32,18,out.data(),out.size(),64,36));assert(out[18*64]==0xff000000u && out[18*64+32]==previewRgb(235,128,128) && out[18*64+63]==0xff000000u);}}
    ParallelPreview parallel;assert(parallel.start());
    for(auto dimensions: {std::vector<unsigned>{2,2,2,1,1}, {8,6,12,5,7}, {16,10,32,17,11}, {2560,1440,2560,1920,1080}, {1080,1920,1080,1920,1080}}){
        unsigned w=dimensions[0],h=dimensions[1],pitch=dimensions[2],ow=dimensions[3],oh=dimensions[4];std::vector<uint8_t> src(size_t(pitch)*h*3/2);unsigned value=7;for(auto& b:src){value=value*1664525+1013904223;b=value>>24;}
        std::vector<uint32_t> scalar(size_t(ow)*oh+2,0x12345678),split=scalar,threaded=scalar;
        assert(previewNv12Filtered(src.data(),src.size(),w,h,pitch,scalar.data()+1,scalar.size()-2,ow,oh));
        if(oh>1){assert(previewNv12Filtered(src.data(),src.size(),w,h,pitch,split.data()+1,split.size()-2,ow,oh,0,oh/2));assert(previewNv12Filtered(src.data(),src.size(),w,h,pitch,split.data()+1,split.size()-2,ow,oh,oh/2,oh));assert(split==scalar);}
        assert(parallel.frame(src.data(),src.size(),w,h,pitch,threaded.data()+1,threaded.size()-2,ow,oh,true));assert(threaded==scalar);
        assert(previewNv12(src.data(),src.size(),w,h,pitch,scalar.data()+1,scalar.size()-2,ow,oh));
        assert(parallel.frame(src.data(),src.size(),w,h,pitch,threaded.data()+1,threaded.size()-2,ow,oh,false));assert(threaded==scalar);
        assert(scalar.front()==0x12345678 && scalar.back()==0x12345678);
    }
    parallel.close();puts("PASS: bilinear known half-pixel values, padded edges, rejected bounds, scalar/split/worker identity including1440p-to1080p");
}
