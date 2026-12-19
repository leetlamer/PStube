#pragma once
#include "audio_tail_clock.h"
#include "native_media_gate.h"
#include "native_worker_attributes.h"
#include "playback_wait.h"
#include <errno.h>
#include <string.h>
#include <time.h>
namespace pstube_native {
inline bool MediaAudioInitialized=false; // All session opens occur serially on the app thread.
class MediaPcm {
    Log log;uint64_t (*clockUs)();pthread_mutex_t mutex=PTHREAD_MUTEX_INITIALIZER;
    pthread_cond_t spaceAvailable=PTHREAD_COND_INITIALIZER;
    pthread_cond_t outputChanged=PTHREAD_COND_INITIALIZER;
    bool bufferingAcknowledged=false;
    unsigned idleWaits=0;
    // Called with mutex held. Recheck the predicate on every wake, including
    // a change of user pause while the video queue is still refilling.
    void waitForOutputChange(){
        ++idleWaits;
        int rc=pthread_cond_wait(&outputChanged,&mutex);
        if(rc){failed=stop=true;pthread_cond_broadcast(&spaceAvailable);}
        pthread_mutex_unlock(&mutex);
    }
    bool timedWaitAvailable=true; // Only the single PCM producer writes this flag.
    pthread_t thread{};bool started=false,ending=false,drained=false,stop=false,failed=false,rebuffering=false;bool pauseRequested=false,pauseAcknowledged=false,videoBuffering=false;bool timedSink=false,nativePortHeld=false,sampleClock=false;uint64_t lastAcceptedUs=0,sampleClockWaitUs=0;
    int port=-1;alignas(16) int16_t ring[64][2048]{};int16_t pending[2048]{};
    unsigned head=0,count=0,partial=0;uint64_t origin=0,frames=0,underruns=0,emptySince=0,emptyUs=0,maxEmptyUs=0,longEmpty=0;unsigned capacity=16;unsigned highwater=0;uint64_t submitLockWaitUs=0;
    static void* entry(void* p){static_cast<MediaPcm*>(p)->work();return nullptr;}
    int submit(const void* samples){if(!MediaSerializeAudioParser && !MediaSerializeVideoAudio)return sceAudioOutOutput(port,samples);
        uint64_t begin=clockUs();
        if(MediaSerializeAudioParser){if(MediaFairAudioParser){while(MediaParserWaiters.load())sceKernelUsleep(100);sceKernelUsleep(250);}pthread_mutex_lock(&MediaAudioParserMutex);}
        // Fixed lock order: audio takes parser then video; decoder takes video only.
        if(MediaSerializeVideoAudio)pthread_mutex_lock(&MediaVideoAudioMutex);submitLockWaitUs+=clockUs()-begin;
        int rc=sceAudioOutOutput(port,samples);
        if(MediaSerializeVideoAudio)pthread_mutex_unlock(&MediaVideoAudioMutex);
        if(MediaSerializeAudioParser)pthread_mutex_unlock(&MediaAudioParserMutex);return rc;}
    void work(){
        struct alignas(256) GuardedBlock {uint64_t before[32];alignas(256) int16_t samples[2048];uint64_t after[32];};
        GuardedBlock blocks[2]{};for(auto& block:blocks)for(unsigned i=0;i<32;++i)block.before[i]=block.after[i]=0x915bc4d6e7fa3280ull;
        unsigned outputIndex=0;uint64_t submitted=0,totalSubmitUs=0,maxSubmitUs=0,slowSubmits=0;bool guardsOk=true;bool hadOutput=false,empty=false;
        auto checkGuards=[&](){for(auto& block:blocks)for(unsigned i=0;i<32;++i)if(block.before[i]!=0x915bc4d6e7fa3280ull || block.after[i]!=0x915bc4d6e7fa3280ull)return false;return true;};
        for(;;){
            pthread_mutex_lock(&mutex);
            if(stop || (!count && ending)){pthread_mutex_unlock(&mutex);break;}
            if(pauseRequested || videoBuffering){pauseAcknowledged=pauseRequested;bufferingAcknowledged=videoBuffering;waitForOutputChange();continue;}
            pauseAcknowledged=bufferingAcknowledged=false;
            if(!count){if(hadOutput && !empty){++underruns;empty=true;emptySince=clockUs();rebuffering=true;log("media_rebuffer_begin audio_frames=%llu",(unsigned long long)frames);}waitForOutputChange();continue;}
            if(rebuffering && count<6 && !ending){waitForOutputChange();continue;}
            if(emptySince){uint64_t gap=clockUs()-emptySince;emptyUs+=gap;origin+=gap;rebuffering=false;log("media_rebuffer_resume pause_us=%llu blocks=%u",(unsigned long long)gap,count);if(gap>maxEmptyUs)maxEmptyUs=gap;if(gap>25000)++longEmpty;emptySince=0;}
            int16_t* block=blocks[outputIndex++%2].samples;memcpy(block,ring[head],sizeof(blocks[0].samples));head=(head+1)%capacity;--count;pthread_cond_signal(&spaceAvailable);
            if(!origin) origin=clockUs();pthread_mutex_unlock(&mutex);
            uint64_t submitBegin=clockUs();int rc=timedSink?sceKernelUsleep(21333):submit(block);uint64_t submitUs=clockUs()-submitBegin;totalSubmitUs+=submitUs;if(submitUs>maxSubmitUs)maxSubmitUs=submitUs;if(submitUs>30000)++slowSubmits;++submitted;guardsOk=checkGuards();if(!guardsOk)rc=-1;
            pthread_mutex_lock(&mutex);if(rc<0){failed=stop=true;pthread_cond_broadcast(&spaceAvailable);}else{frames+=1024;lastAcceptedUs=clockUs();}pthread_mutex_unlock(&mutex);
            if(rc<0) break;hadOutput=true;empty=false;
        }
        pthread_mutex_lock(&mutex);bool cancelled=stop;pthread_mutex_unlock(&mutex);
        if(!cancelled && !timedSink && submit(nullptr)<0){pthread_mutex_lock(&mutex);failed=true;pthread_mutex_unlock(&mutex);}
        log("media_output_timing calls=%llu total_submit_us=%llu max_submit_us=%llu submits_over_30ms=%llu",(unsigned long long)submitted,(unsigned long long)totalSubmitUs,(unsigned long long)maxSubmitUs,(unsigned long long)slowSubmits);
        log("media_audio_parser_serialization enabled=%d fair=%d audio_lock_wait_us=%llu",MediaSerializeAudioParser,MediaFairAudioParser,(unsigned long long)submitLockWaitUs);
        guardsOk=guardsOk && checkGuards();log("media_output_guards ok=%d blocks=%llu alignment=256 double_buffer=1 native_submit=%d native_port=%d",guardsOk,(unsigned long long)submitted,!timedSink,!timedSink || nativePortHeld);
        pthread_mutex_lock(&mutex);
        if(!guardsOk)failed=true;
        drained=ending && !count && !failed && !stop;
        if(drained)rebuffering=false;
        pthread_mutex_unlock(&mutex);
    }
    bool block(){
        uint64_t until=clockUs()+5000000;
        for(;;){pthread_mutex_lock(&mutex);
            if(stop || failed){pthread_mutex_unlock(&mutex);return false;}
            if(pauseRequested || videoBuffering)until=clockUs()+5000000;
            if(count<capacity){memcpy(ring[(head+count)%capacity],pending,sizeof(pending));++count;if(count==1 || count==6)pthread_cond_signal(&outputChanged);if(count>highwater)highwater=count;partial=0;pthread_mutex_unlock(&mutex);return true;}
            // The consumer releases one slot per output block (about 21 ms).
            // A timed wait also preserves the producer watchdog while paused.
            bool running=started;
#ifndef PSTUBE_NATIVE_BUFFERED
            if(!running){pthread_mutex_unlock(&mutex);log("media_pcm_prestart_full=1");return false;}
#else
            (void)running;
#endif
            if(clockUs()>=until){pthread_mutex_unlock(&mutex);log("media_pcm_write_timeout=1");return false;}
            if(!timedWaitAvailable){pthread_mutex_unlock(&mutex);sceKernelUsleep(2000);continue;}
            timespec wake{};
            int rc=clock_gettime(CLOCK_REALTIME,&wake);
            if(!rc){
                wake.tv_nsec+=100000000;
                if(wake.tv_nsec>=1000000000){++wake.tv_sec;wake.tv_nsec-=1000000000;}
                rc=pthread_cond_timedwait(&spaceAvailable,&mutex,&wake);
            }
            pthread_mutex_unlock(&mutex);
            if(rc && rc!=ETIMEDOUT){
                timedWaitAvailable=false;
                log("media_pcm_wait_fallback rc=%d",rc);
            }
        }
    }
public:
    static constexpr unsigned StreamingReserveBlocks=64,StartupReserveBlocks=8;

    void debugMetrics(unsigned& bufferedMs,uint64_t& underrunTotal){pthread_mutex_lock(&mutex);bufferedMs=unsigned(uint64_t(count)*1024*1000/48000);underrunTotal=underruns;pthread_mutex_unlock(&mutex);}

    MediaPcm(Log logger,uint64_t (*timer)()):log(logger),clockUs(timer){}
    ~MediaPcm(){finish(false);pthread_cond_destroy(&outputChanged);pthread_cond_destroy(&spaceAvailable);pthread_mutex_destroy(&mutex);}
    void configureSampleClock(bool enabled){sampleClock=enabled;log("media_sample_clock enabled=%d estimate=accepted_blocks_minus_one_plus_capped_elapsed",enabled);}
    bool configureCapacity(unsigned blocks){if(started || count || blocks<6 || blocks>64)return false;capacity=blocks;log("media_pcm_capacity blocks=%u milliseconds=%u bytes=%u",capacity,capacity*1024*1000/48000,capacity*4096);return true;}
    bool openPortOnlySink(){if(!open())return false;timedSink=nativePortHeld=true;log("media_audio_port_only enabled=1 native_submit=0");return true;}
    bool openTimedSink(){timedSink=true;port=1;log("media_audio_timed_sink enabled=1 native_output=0");return true;}
    bool open(){auto volatile init=&sceAudioOutInit;if(!init) return false;int rc=0;if(!MediaAudioInitialized){rc=init();log("media_audio_init rc=0x%08x",(unsigned)rc);if(rc)return false;MediaAudioInitialized=true;}else log("media_audio_init reused=1");
        port=sceAudioOutOpen(PS5_USER_ID_SYSTEM,0,0,1024,48000,1);log("media_audio_open handle=0x%08x user=system type=main index=0 frames=1024 rate=48000 format=s16_stereo audible_confirmation_required=1",(unsigned)port);return port>=1;}
    bool write(const int16_t* data,unsigned samples){while(samples){unsigned n=samples<1024-partial?samples:1024-partial;memcpy(pending+partial*2,data,n*4);partial+=n;data+=n*2;samples-=n;if(partial==1024 && !block()) return false;}return true;}
    bool start(){if(started) return true;pthread_mutex_lock(&mutex);bool ready=count>0;pthread_mutex_unlock(&mutex);if(!ready){log("media_audio_prebuffer_empty=1");return false;}
        const auto* attr=nativeWorkerAttributes.get();int rc=attr?pthread_create(&thread,attr,entry,this):ENOMEM;pthread_mutex_lock(&mutex);started=rc==0;pthread_mutex_unlock(&mutex);log("media_audio_start rc=%d",rc);return started;}
    bool endInput(){
        if(partial){memset(pending+partial*2,0,(1024-partial)*4);if(!block())return false;}
        pthread_mutex_lock(&mutex);ending=true;pthread_cond_signal(&outputChanged);pthread_mutex_unlock(&mutex);return true;
    }
    void cancel(){pthread_mutex_lock(&mutex);stop=true;pthread_cond_signal(&outputChanged);pthread_cond_broadcast(&spaceAvailable);pthread_mutex_unlock(&mutex);}
    bool unhealthy(){pthread_mutex_lock(&mutex);bool value=failed || stop;pthread_mutex_unlock(&mutex);return value;}
    bool prebuffer(unsigned blocks,uint64_t timeout){uint64_t until=clockUs()+timeout;
        while(clockUs()<until){pthread_mutex_lock(&mutex);unsigned ready=count;bool finished=ending;bool bad=failed || stop;pthread_mutex_unlock(&mutex);
            if(bad || (finished && !ready))return false;if(ready>=blocks || (finished && ready)){log("media_prebuffer blocks=%u target=%u queued_ms=%u",ready,blocks,ready*1024*1000/48000);return true;}sceKernelUsleep(500);}
        log("media_prebuffer_timeout=1");return false;}
    bool clockSnapshot(uint64_t& mediaUs){
        pthread_mutex_lock(&mutex);uint64_t now=clockUs();
        uint64_t elapsed=lastAcceptedUs && now>lastAcceptedUs?now-lastAcceptedUs:0;if(elapsed>21333)elapsed=21333;
        mediaUs=audioPositionUs(frames,elapsed);
        bool ok=sampleClock && started && frames>=1024 && !failed && !stop && !pauseRequested && !videoBuffering && (!rebuffering || (ending && !count));
        pthread_mutex_unlock(&mutex);return ok;
    }
    bool videoTarget(uint64_t timestamp,uint64_t& target,bool finalPicture=false,PlaybackWait* controls=nullptr){
        uint64_t begin=clockUs(),until=begin+10000000,lastMediaUs=0,nextPoll=begin+40000;
        while(clockUs()<until){pthread_mutex_lock(&mutex);
            bool bad=failed || stop;bool ready=origin && !rebuffering;uint64_t now=clockUs();target=origin+timestamp;
            if(sampleClock){uint64_t elapsed=audioClockElapsed(lastAcceptedUs && now>lastAcceptedUs?now-lastAcceptedUs:0,finalPicture,drained);
                uint64_t mediaUs=audioPositionUs(frames,elapsed);
                // A large source timestamp gap can need more than ten seconds of
                // healthy audio playback. Timeout only when audio stops advancing.
                if(mediaUs>lastMediaUs || pauseRequested)until=now+10000000;
                lastMediaUs=mediaUs;ready=frames>=1024 && !pauseRequested && !videoBuffering && !rebuffering && mediaUs>=timestamp;target=now;}

            pthread_mutex_unlock(&mutex);if(bad)return false;
            // Recheck the audio clock while waiting, so a new underrun freezes video.
            if(ready && clockUs()>=target){if(sampleClock)sampleClockWaitUs+=clockUs()-begin;return true;}
            if(controls && !controls->service(clockUs,nextPoll,until))return false;
            sceKernelUsleep(500);
        }
        pthread_mutex_lock(&mutex);
        bool atEnd=drained;
        pthread_mutex_unlock(&mutex);
        log("media_video_clock_timeout=1 target_us=%llu audio_us=%llu waited_us=%llu eligible_tail=%d drained=%d",
            (unsigned long long)timestamp,(unsigned long long)lastMediaUs,
            (unsigned long long)(clockUs()-begin),finalPicture,atEnd);
        return false;
    }
    void setVideoBuffering(bool hold){
        pthread_mutex_lock(&mutex);
        videoBuffering=hold;
        bufferingAcknowledged=false;
        pthread_cond_signal(&outputChanged);
        pthread_mutex_unlock(&mutex);
    }
    // A refill hold and a user pause are independent. Closing a dialog
    // must not restart audio while the video queue is empty.
    struct BufferHold {
        MediaPcm& pcm;
        bool requestPause(bool hold){pcm.setVideoBuffering(hold);return !pcm.unhealthy();}
        bool pauseStatus(uint64_t& accepted){
            pthread_mutex_lock(&pcm.mutex);
            accepted=pcm.frames;
            bool ack=pcm.bufferingAcknowledged || pcm.drained;
            pthread_mutex_unlock(&pcm.mutex);
            return ack;
        }
    };
    bool requestPause(bool paused){pthread_mutex_lock(&mutex);bool ok=started && sampleClock && !failed && !stop;
        if(ok){pauseRequested=paused;if(paused)pauseAcknowledged=false;pthread_cond_signal(&outputChanged);}pthread_mutex_unlock(&mutex);return ok;}
    bool pauseStatus(uint64_t& accepted){pthread_mutex_lock(&mutex);accepted=frames;bool held=pauseRequested && (pauseAcknowledged || drained);pthread_mutex_unlock(&mutex);return held;}
    bool isPaused(){pthread_mutex_lock(&mutex);bool held=pauseRequested;pthread_mutex_unlock(&mutex);return held;}
    bool pauseFor(unsigned durationUs){
        if(!durationUs || durationUs>2200000)return false;
        pthread_mutex_lock(&mutex);bool ready=started && sampleClock && !failed && !stop;
        if(ready){pauseAcknowledged=false;pauseRequested=true;pthread_cond_signal(&outputChanged);}pthread_mutex_unlock(&mutex);if(!ready)return false;
        uint64_t begin=clockUs(),until=begin+1000000,accepted=0;bool acknowledged=false;
        while(clockUs()<until){pthread_mutex_lock(&mutex);acknowledged=pauseAcknowledged;accepted=frames;bool bad=failed || stop;pthread_mutex_unlock(&mutex);if(acknowledged || bad)break;sceKernelUsleep(500);}
        if(!acknowledged){pthread_mutex_lock(&mutex);pauseRequested=false;pthread_cond_signal(&outputChanged);pthread_mutex_unlock(&mutex);log("media_pause_ack_timeout=1");return false;}
        log("media_pause_begin accepted_frames=%llu ack_us=%llu hold_us=%u",(unsigned long long)accepted,(unsigned long long)(clockUs()-begin),durationUs);
        uint64_t hold=clockUs();while(clockUs()-hold<durationUs)sceKernelUsleep(1000);
        pthread_mutex_lock(&mutex);bool ok=!failed && !stop && frames==accepted;pauseRequested=false;pthread_cond_signal(&outputChanged);pthread_mutex_unlock(&mutex);
        log("media_pause_result ok=%d accepted_frames=%llu frames_unchanged=%d held_us=%llu",ok,(unsigned long long)accepted,ok,(unsigned long long)(clockUs()-hold));return ok;
    }
    bool holdPausedForStop(unsigned durationUs){
        if(!durationUs || durationUs>2000000 || !requestPause(true))return false;
        uint64_t until=clockUs()+1000000,accepted=0;bool ack=false;
        while(clockUs()<until){ack=pauseStatus(accepted);if(ack || unhealthy())break;sceKernelUsleep(500);}
        if(!ack){log("media_stop_pause_ack_failed=1");return false;}
        uint64_t begin=clockUs();while(clockUs()-begin<durationUs){if(unhealthy())return false;sceKernelUsleep(1000);}
        uint64_t after=0;bool ok=pauseStatus(after) && after==accepted;
        log("media_stop_paused_hold ok=%d accepted_frames=%llu frames_unchanged=%d held_us=%llu remains_paused=%d",ok,(unsigned long long)accepted,after==accepted,(unsigned long long)(clockUs()-begin),isPaused());return ok;
    }
    uint64_t first(){pthread_mutex_lock(&mutex);uint64_t v=origin;pthread_mutex_unlock(&mutex);return v;}
    bool finish(bool drain){if(port<1) return true;
        if(drain && partial){memset(pending+partial*2,0,(1024-partial)*4);if(!block()) drain=false;}
        pthread_mutex_lock(&mutex);ending=true;if(!drain || !started) stop=true;pthread_cond_signal(&outputChanged);pthread_cond_broadcast(&spaceAvailable);pthread_mutex_unlock(&mutex);
        if(started){pthread_join(thread,nullptr);started=false;}
        int rc=timedSink && !nativePortHeld?0:sceAudioOutClose(port);port=-1;bool ok=!failed && rc==0;
        log("media_output_idle_waits count=%u",idleWaits);
        log("media_sample_clock_result enabled=%d wait_us=%llu",sampleClock,(unsigned long long)sampleClockWaitUs);
        log("media_pcm_result ok=%d frames=%llu starvation_events=%llu close_rc=0x%08x queue_highwater=%u empty_total_us=%llu empty_max_us=%llu empty_over_25ms=%llu",ok,(unsigned long long)frames,(unsigned long long)underruns,(unsigned)rc,highwater,(unsigned long long)emptyUs,(unsigned long long)maxEmptyUs,(unsigned long long)longEmpty);return ok;}
};
}
