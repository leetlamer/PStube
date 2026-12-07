#pragma once
#include <cstdint>
#include <cstring>

namespace pstube_native {
inline void interleaveLiveChroma(uint8_t* dest,const uint8_t* u,const uint8_t* v,unsigned samples){
    unsigned x=0;
#if defined(__clang__)
    using Bytes=uint8_t __attribute__((vector_size(16)));
    for(;x+16<=samples;x+=16){
        Bytes a,b;
        memcpy(&a,u+x,16);
        memcpy(&b,v+x,16);
        Bytes low=__builtin_shufflevector(a,b,0,16,1,17,2,18,3,19,4,20,5,21,6,22,7,23);
        Bytes high=__builtin_shufflevector(a,b,8,24,9,25,10,26,11,27,12,28,13,29,14,30,15,31);
        memcpy(dest+2*x,&low,16);
        memcpy(dest+2*x+16,&high,16);
    }
#endif
    for(;x<samples;++x){
        dest[2*x]=u[x];
        dest[2*x+1]=v[x];
    }
}
}
