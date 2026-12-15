#include "../experimental/native-decoder/audio_index_storage.h"
#include "../experimental/native-decoder/audio_tail_clock.h"
#include <cassert>
#include <cstdlib>
#include <thread>

using namespace pstube_native;
static bool denyHeap=false;
static unsigned denials=0;
// Model FFmpeg 7.1.5 av_fast_realloc and the PS5 realloc hook with a
// deterministic native heap failure. The production pool owns every resize.
static void* fast(void* old,unsigned* capacity,size_t minimum){
    if(minimum<=*capacity)return old;
    size_t bytes=minimum+minimum/16+32;
    void* next=nullptr;
    if(!liveAllocationPool.resize(old,bytes,next)){
        if(denyHeap && bytes>=65536)++denials;
        else next=realloc(old,bytes);
    }
    *capacity=next?unsigned(bytes):0;
    return next;
}
static void runFragments(bool usePool){
    AudioIndexStats stats;
    unsigned cap=0,timeCap=0;
    uint8_t* index=nullptr;
    void* timing=nullptr;
    // 430 AAC packets per fragment. The sixth growth crosses 64 KiB
    // after exactly 2,201,600 decoded samples. Force additional relocations.
    size_t written=0;
    for(unsigned fragment=1;fragment<=150;++fragment){
        size_t wanted=fragment*430*24;
        AudioIndexScope scope(usePool?&stats:nullptr);
        auto* next=static_cast<uint8_t*>(resizeAudioIndex(index,&cap,wanted,fast));
        if(!next){
            assert(!usePool && fragment==6 && written/24*1024==2201600);
            free(index);free(timing);
            return;
        }
        index=next;
        assert(cap>=wanted);
        if(written)assert(index[0]==1 && index[written-1]==fragment-1);
        memset(index+written,fragment,wanted-written);
        written=wanted;
        timing=resizeAudioIndex(timing,&timeCap,fragment*430*8,fast);
        assert(timing);
    }
    assert(usePool && stats.pooled==2 && !stats.failures && !stats.missed);
    for(size_t i=0;i<written;++i)assert(index[i]==1+i/(430*24));
    assert(liveAllocationPool.release(index) && liveAllocationPool.release(timing));
}
int main(){
    constexpr size_t bytes=8*1024*1024;
    void* memory=nullptr;
    assert(posix_memalign(&memory,16384,bytes)==0);
    assert(liveAllocationPool.bind(memory,bytes));
    denyHeap=true;
    runFragments(false);
    assert(denials==1);
    for(int i=0;i<12;++i)runFragments(true);
    assert(denials==1 && !liveAllocationPool.live && !liveAllocationPool.invalid);
    AudioIndexStats stats;
    {
        AudioIndexScope scope(&stats);
        std::thread video([]{
            unsigned cap=0;
            void* p=resizeAudioIndex(nullptr,&cap,8192,fast);
            assert(p && !liveAllocationPool.release(p));
            free(p);
        });
        video.join();
        assert(!stats.pooled);
        unsigned cap=0;
        auto* original=static_cast<uint8_t*>(resizeAudioIndex(nullptr,&cap,64,fast));
        assert(original);
        *original=123;
        assert(!resizeAudioIndex(original,&cap,bytes+1,fast));
        assert(!cap && stats.failures==1 && *original==123);
        assert(liveAllocationPool.release(original));
    }
    assert(!AudioIndexScope::currentThread() && liveAllocationPool.unbind());
    free(memory);
    {
        AudioIndexScope scope(&stats);
        unsigned cap=0;
        void* p=resizeAudioIndex(nullptr,&cap,1024,fast);
        assert(p && stats.missed==1);
        free(p);
    }
    // Reproduce the 23,334 us shortfall seen after the last PCM block.
    assert(audioClockElapsed(44667,true,true)==44667);
    assert(audioClockElapsed(1000000,true,true)==71333);
    assert(audioClockElapsed(1000000,false,true)==21333);
    assert(audioClockElapsed(1000000,true,false)==21333);
    assert(audioClockElapsed(500,true,true)==500);
}
