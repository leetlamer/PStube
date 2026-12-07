#include "../experimental/native-decoder/live_allocation_pool.h"
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <vector>

int main(){
    using Pool=pstube_native::LiveAllocationPool;
    constexpr size_t frameBytes=11658240;
    void* memory=nullptr;
    assert(posix_memalign(&memory,16384,Pool::MaxBytes)==0);
    Pool pool;
    for(size_t budget:{Pool::Bytes,Pool::MaxBytes/2,Pool::MaxBytes}){
        assert(pool.bind(memory,budget) && pool.capacity()==budget);
        std::vector<void*> frames;
        for(int i=0;i<12;++i){
            void* frame=pool.fallback(frameBytes);
            if(!frame)break;
            frames.push_back(frame);
        }
        assert(frames.size()==std::min<size_t>(12,budget/((frameBytes+16383)/16384*16384)));
        if(budget==Pool::MaxBytes){
            for(int i=0;i<7;++i){
                void* frame=pool.fallback(3*1024*1024);
                assert(frame);frames.push_back(frame);
            }
            assert(!pool.spaceExhausted);
        }
        for(void* frame:frames)assert(pool.release(frame));
        auto* region=static_cast<unsigned char*>(pool.fallback(budget-16384));
        assert(region);region[0]=97;
        void* grown=nullptr;assert(pool.resize(region,budget,grown) && grown==region && region[0]==97);
        assert(pool.release(grown) && pool.unbind() && !pool.capacity());
    }
    free(memory);
    puts("PASS: 64/128/256 MiB media budgets, simultaneous VP9 frame allocations and in-place growth at top of pool");
}
