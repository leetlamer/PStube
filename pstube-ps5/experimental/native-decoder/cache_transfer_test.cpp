#include "cache_transfer.h"
#include <assert.h>
#include <vector>
#include <stdio.h>
using namespace pstube_native;
int main(){
    std::vector<uintptr_t> lines;auto add=[&](uintptr_t n){lines.push_back(n);};
    assert(visitTransferLines(reinterpret_cast<void*>(0x1041),127,add));assert((lines==std::vector<uintptr_t>{0x1040,0x1080}));
    lines.clear();assert(visitTransferLines(reinterpret_cast<void*>(0x107f),2,add));assert((lines==std::vector<uintptr_t>{0x1040,0x1080}));
    lines.clear();assert(visitTransferLines(reinterpret_cast<void*>(UINTPTR_MAX),1,add));assert(lines.size()==1 && lines[0]==(UINTPTR_MAX&~uintptr_t(63)));
    lines.clear();assert(!visitTransferLines(reinterpret_cast<void*>(UINTPTR_MAX),2,add) && lines.empty());assert(!visitTransferLines(nullptr,1,add));assert(visitTransferLines(nullptr,0,add));
    alignas(64) unsigned char buffer[128]{};assert(transferNativeCache(buffer+1,127));puts("PASS: exact cache-line coverage, crossing edges, terminal address, overflow rejection and owned-buffer operation");
}
