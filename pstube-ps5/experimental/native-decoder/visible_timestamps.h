#pragma once
#include <stdint.h>
namespace pstube_native {
// Worker-owned: timestamps outlive the input packet until a written output arrives.
class VisibleTimestamps {
    int64_t values[32]{};unsigned read=0,write=0;int64_t last=-1;
public:
    unsigned highwater=0;
    unsigned size()const{return write-read;}
    bool push(int64_t pts){if(pts<0 || pts<=last || size()==32)return false;values[write++%32]=pts;last=pts;if(size()>highwater)highwater=size();return true;}
    bool pop(int64_t& pts){if(read==write)return false;pts=values[read++%32];return true;}
};
}
