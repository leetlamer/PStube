#include "visible_timestamps.h"
#include <assert.h>
#include <stdio.h>
using namespace pstube_native;
int main(){VisibleTimestamps q;int64_t value=-1;assert(!q.pop(value) && !q.push(-1));for(int i=0;i<32;++i)assert(q.push(i*16667));assert(!q.push(32*16667));for(int i=0;i<32;++i){assert(q.pop(value) && value==i*16667);}assert(!q.pop(value) && !q.push(0));for(int i=32;i<3632;++i){assert(q.push(i*16667));assert(q.pop(value) && value==i*16667);}assert(q.size()==0 && q.highwater==32);puts("PASS: visible timestamp bounds, monotonicity, wrap and complete minute");}
