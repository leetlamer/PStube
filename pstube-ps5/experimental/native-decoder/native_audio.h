#pragma once
#include "sync_tone.h"
#include <atomic>
#include <pthread.h>
extern "C" int sceKernelUsleep(unsigned);
namespace pstube_native {
class NativeAudio {
    Log log;uint64_t (*clockUs)();int handle=-1;pthread_t thread{};bool started=false,initialized=false;
    std::atomic<bool> stop{false},failed{false};std::atomic<uint64_t> origin{0};
    uint64_t blocks=0,frames=0,maxOutputUs=0,elapsedUs=0;
    static void* entry(void* p){static_cast<NativeAudio*>(p)->work();return nullptr;}
    void work() {
        alignas(16) int16_t pcm[2048];uint64_t start=clockUs();origin.store(start);
        for(unsigned block=0;block<94 && !stop.load();++block) {
            for(unsigned i=0;i<1024;++i) pcm[2*i]=pcm[2*i+1]=syncToneSample(uint64_t(block)*1024+i);
            uint64_t before=clockUs();int rc=sceAudioOutOutput(handle,pcm);uint64_t after=clockUs();
            if(rc<0){failed=true;break;}
            ++blocks;frames+=1024;if(after-before>maxOutputUs) maxOutputUs=after-before;
        }
        // Public PS5 audio path uses null output to drain the last block.
        if(!stop.load() && sceAudioOutOutput(handle,nullptr)<0) failed=true;
        elapsedUs=clockUs()-start;
    }
public:
    NativeAudio(Log logger,uint64_t (*timer)()):log(logger),clockUs(timer){}
    ~NativeAudio(){stop=true;finish();}
    bool start() {
        if(started || handle>=0) return false;
        auto volatile init=&sceAudioOutInit;
        if(!init){log("native_audio_import_missing=1");return false;}
        int rc=0;
        if(!initialized){rc=init();log("native_audio_init rc=0x%08x",(unsigned)rc);if(rc!=0) return false;initialized=true;}
        handle=sceAudioOutOpen(PS5_USER_ID_SYSTEM,0,0,1024,48000,1);
        log("native_audio_open handle=0x%08x",(unsigned)handle);if(handle<1) {handle=-1;return false;}
        stop=false;failed=false;origin=0;blocks=frames=maxOutputUs=elapsedUs=0;
        pthread_attr_t attr;rc=pthread_attr_init(&attr);
        if(!rc){rc=pthread_attr_setstacksize(&attr,1024*1024);if(!rc) rc=pthread_create(&thread,&attr,entry,this);pthread_attr_destroy(&attr);}
        started=rc==0;log("native_audio_thread rc=%d",rc);
        if(!started){sceAudioOutClose(handle);handle=-1;return false;}
        uint64_t until=clockUs()+2000000;
        while(!origin.load() && clockUs()<until) sceKernelUsleep(1000);
        return origin.load()!=0 && !failed.load();
    }
    uint64_t firstOutput() const {return origin.load();}
    bool finish() {
        bool hadSession=started || handle>=0;
        if(started){pthread_join(thread,nullptr);started=false;}
        bool ok=!failed.load() && blocks==94 && frames==96256;
        if(handle>=0){int rc=sceAudioOutClose(handle);log("native_audio_close rc=0x%08x",(unsigned)rc);ok=ok && rc==0;handle=-1;}
        if(hadSession && blocks) log("native_audio_result ok=%d blocks=%llu frames=%llu source_frames=96000 padded_frames=256 elapsed_us=%llu max_output_us=%llu",
            ok,(unsigned long long)blocks,(unsigned long long)frames,(unsigned long long)elapsedUs,(unsigned long long)maxOutputUs);
        return ok;
    }
};
}
