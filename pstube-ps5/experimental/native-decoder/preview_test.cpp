#include "parallel_preview.h"
#include <assert.h>
#include <stdio.h>
#include <vector>
using namespace pstube_native;
int main() {
    assert(previewRgb(16,128,128)==0xff000000u);
    assert(previewRgb(235,128,128)==0xffffffffu);
    uint8_t source[]={16,235,7,7,235,16,7,7,128,128,7,7};
    uint32_t out[]={0x12345678,0,0,0,0,0x87654321};
    assert(previewNv12(source,sizeof(source),2,2,4,out+1,4,2,2));
    assert(out[0]==0x12345678 && out[5]==0x87654321);
    assert(out[1]==0xff000000 && out[2]==0xffffffff && out[3]==0xffffffff && out[4]==0xff000000);
    assert(!previewNv12(source,11,2,2,4,out+1,4,2,2));
    assert(!previewNv12(source,12,2,2,1,out+1,4,2,2));
    assert(!previewNv12(source,12,2,2,4,out+1,3,2,2));
    assert(!previewNv12(source,12,3,2,4,out+1,4,2,2));
    uint32_t large[16]{};assert(previewNv12(source,12,2,2,4,large,16,4,4));
    assert(large[0]==0xff000000 && large[3]==0xffffffff && large[12]==0xffffffff && large[15]==0xff000000);
    // Compare exact pixels to the original scalar mapping, including padding and fallback.
    ParallelPreview parallel;assert(parallel.start());
    const unsigned sizes[][4]={{3840,2160,1920,1080},{2560,1440,1920,1080},{1920,1080,1920,1080},{638,358,317,179},{2,2,4000,3}};
    for(const auto& size:sizes){unsigned w=size[0],h=size[1],ow=size[2],oh=size[3],pitch=w+16;std::vector<uint8_t> input(size_t(pitch)*h*3/2);
        for(size_t i=0;i<input.size();++i)input[i]=static_cast<uint8_t>((i*37+i/97)%256);
        std::vector<uint32_t> actual(size_t(ow)*oh+2,0x12345678);assert(previewNv12(input.data(),input.size(),w,h,pitch,actual.data()+1,size_t(ow)*oh,ow,oh));
        assert(actual.front()==0x12345678 && actual.back()==0x12345678);
        std::vector<uint32_t> threaded(actual.size(),0x12345678);for(unsigned repeat=0;repeat<3;++repeat){assert(parallel.frame(input.data(),input.size(),w,h,pitch,threaded.data()+1,size_t(ow)*oh,ow,oh));assert(threaded==actual);}

        for(unsigned y=0;y<oh;++y)for(unsigned x=0;x<ow;++x){unsigned sy=uint64_t(y)*h/oh,sx=uint64_t(x)*w/ow;size_t uv=size_t(pitch)*h+size_t(sy/2)*pitch+(sx&~1u);
            assert(actual[1+size_t(y)*ow+x]==previewRgb(input[size_t(sy)*pitch+sx],input[uv],input[uv+1]));}}
    assert(!parallel.frame(nullptr,0,2,2,2,out,4,2,2));parallel.close();parallel.close();assert(parallel.start());parallel.close();
    puts("PASS: NV12 stride, black/white levels, scaling and buffer bounds");
}
