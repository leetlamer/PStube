#pragma once
#include "native_worker_attributes.h"
extern "C" {
#include <libavformat/avformat.h>
#include <libavcodec/avcodec.h>
#include <libswresample/swresample.h>
}
#include <pthread.h>
#include "allocation_audit.h"
#include "audio_tail_clock.h"
#include <atomic>
namespace pstube_native {
inline Log MediaLog=nullptr;
inline void mediaAvLog(void*,int level,const char* format,va_list args){
    if(level>AV_LOG_WARNING || !MediaLog)return;
    char line[512];vsnprintf(line,sizeof(line),format,args);MediaLog("ffmpeg level=%d %s",level,line);
}

inline void timingNoteForMedia(const char* format,...) {
    if(!strncmp(format,"enter Decode",12) || !strncmp(format,"enter Flush",11) ||
       !strncmp(format,"hardware_picture_validated",26) || !strncmp(format,"picture valid=1 error=0",22))return;
    va_list args;va_start(args,format);char line[1024];vsnprintf(line,sizeof(line),format,args);va_end(args);
    if(!strncmp(line,"picture valid=1 error=0",22)) return;
    if((!strncmp(line,"decode rc=",10) && strstr(line,"rc=0x00000000") && strstr(line,"error=0")) || !strncmp(line,"flush rc=0x00000000",19)) return;
    if(MediaLog) MediaLog("%s",line);
}

inline bool MediaAudioInitialized=false; // All session opens occur serially on the app thread.
class MediaPcm {
    Log log;uint64_t (*clockUs)();pthread_mutex_t mutex=PTHREAD_MUTEX_INITIALIZER;
    pthread_cond_t spaceAvailable=PTHREAD_COND_INITIALIZER;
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
            if(pauseRequested || videoBuffering){pauseAcknowledged=pauseRequested;pthread_mutex_unlock(&mutex);sceKernelUsleep(500);continue;}
            pauseAcknowledged=false;
            if(!count){if(hadOutput && !empty){++underruns;empty=true;emptySince=clockUs();rebuffering=true;log("media_rebuffer_begin audio_frames=%llu",(unsigned long long)frames);}pthread_mutex_unlock(&mutex);sceKernelUsleep(500);continue;}
            if(rebuffering && count<6 && !ending){pthread_mutex_unlock(&mutex);sceKernelUsleep(500);continue;}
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
        pthread_mutex_unlock(&mutex);
    }
    bool block(){
        uint64_t until=clockUs()+5000000;
        for(;;){pthread_mutex_lock(&mutex);
            if(stop || failed){pthread_mutex_unlock(&mutex);return false;}
            if(pauseRequested || videoBuffering)until=clockUs()+5000000;
            if(count<capacity){memcpy(ring[(head+count)%capacity],pending,sizeof(pending));++count;if(count>highwater)highwater=count;partial=0;pthread_mutex_unlock(&mutex);return true;}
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
    ~MediaPcm(){finish(false);pthread_cond_destroy(&spaceAvailable);pthread_mutex_destroy(&mutex);}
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
        pthread_mutex_lock(&mutex);ending=true;pthread_mutex_unlock(&mutex);return true;
    }
    void cancel(){pthread_mutex_lock(&mutex);stop=true;pthread_cond_broadcast(&spaceAvailable);pthread_mutex_unlock(&mutex);}
    bool unhealthy(){pthread_mutex_lock(&mutex);bool value=failed || stop;pthread_mutex_unlock(&mutex);return value;}
    bool prebuffer(unsigned blocks,uint64_t timeout){uint64_t until=clockUs()+timeout;
        while(clockUs()<until){pthread_mutex_lock(&mutex);unsigned ready=count;bool finished=ending;bool bad=failed || stop;pthread_mutex_unlock(&mutex);
            if(bad || (finished && !ready))return false;if(ready>=blocks || (finished && ready)){log("media_prebuffer blocks=%u target=%u queued_ms=%u",ready,blocks,ready*1024*1000/48000);return true;}sceKernelUsleep(500);}
        log("media_prebuffer_timeout=1");return false;}
    bool clockSnapshot(uint64_t& mediaUs){
        pthread_mutex_lock(&mutex);uint64_t now=clockUs();
        uint64_t elapsed=lastAcceptedUs && now>lastAcceptedUs?now-lastAcceptedUs:0;if(elapsed>21333)elapsed=21333;
        mediaUs=frames>=1024?(frames-1024)*1000000/48000+elapsed:0;
        bool ok=sampleClock && started && frames>=1024 && !failed && !stop && !pauseRequested && !videoBuffering && (!rebuffering || (ending && !count));
        pthread_mutex_unlock(&mutex);return ok;
    }
    bool videoTarget(uint64_t timestamp,uint64_t& target,bool finalPicture=false){
        uint64_t begin=clockUs(),until=begin+10000000,lastMediaUs=0;
        while(clockUs()<until){pthread_mutex_lock(&mutex);
            bool bad=failed || stop;bool ready=origin && !rebuffering;uint64_t now=clockUs();target=origin+timestamp;
            if(sampleClock){uint64_t elapsed=audioClockElapsed(lastAcceptedUs && now>lastAcceptedUs?now-lastAcceptedUs:0,finalPicture,drained);
                uint64_t mediaUs=frames>=1024?(frames-1024)*1000000/48000+elapsed:0;
                // A large source timestamp gap can need more than ten seconds of
                // healthy audio playback. Timeout only when audio stops advancing.
                if(mediaUs>lastMediaUs || pauseRequested)until=now+10000000;
                lastMediaUs=mediaUs;ready=frames>=1024 && !pauseRequested && !rebuffering && mediaUs>=timestamp;target=now;}

            pthread_mutex_unlock(&mutex);if(bad)return false;
            // Recheck the audio clock while waiting, so a new underrun freezes video.
            if(ready && clockUs()>=target){if(sampleClock)sampleClockWaitUs+=clockUs()-begin;return true;}sceKernelUsleep(500);
        }log("media_video_clock_timeout=1 target_us=%llu audio_us=%llu waited_us=%llu",(unsigned long long)timestamp,(unsigned long long)lastMediaUs,(unsigned long long)(clockUs()-begin));return false;
    }
    void setVideoBuffering(bool hold){
        pthread_mutex_lock(&mutex);
        videoBuffering=hold;
        pthread_mutex_unlock(&mutex);
    }
    bool requestPause(bool paused){pthread_mutex_lock(&mutex);bool ok=started && sampleClock && !failed && !stop;
        if(ok){pauseRequested=paused;if(paused)pauseAcknowledged=false;}pthread_mutex_unlock(&mutex);return ok;}
    bool pauseStatus(uint64_t& accepted){pthread_mutex_lock(&mutex);accepted=frames;bool held=pauseRequested && pauseAcknowledged;pthread_mutex_unlock(&mutex);return held;}
    bool isPaused(){pthread_mutex_lock(&mutex);bool held=pauseRequested;pthread_mutex_unlock(&mutex);return held;}
    bool pauseFor(unsigned durationUs){
        if(!durationUs || durationUs>2200000)return false;
        pthread_mutex_lock(&mutex);bool ready=started && sampleClock && !failed && !stop;
        if(ready){pauseAcknowledged=false;pauseRequested=true;}pthread_mutex_unlock(&mutex);if(!ready)return false;
        uint64_t begin=clockUs(),until=begin+1000000,accepted=0;bool acknowledged=false;
        while(clockUs()<until){pthread_mutex_lock(&mutex);acknowledged=pauseAcknowledged;accepted=frames;bool bad=failed || stop;pthread_mutex_unlock(&mutex);if(acknowledged || bad)break;sceKernelUsleep(500);}
        if(!acknowledged){pthread_mutex_lock(&mutex);pauseRequested=false;pthread_mutex_unlock(&mutex);log("media_pause_ack_timeout=1");return false;}
        log("media_pause_begin accepted_frames=%llu ack_us=%llu hold_us=%u",(unsigned long long)accepted,(unsigned long long)(clockUs()-begin),durationUs);
        uint64_t hold=clockUs();while(clockUs()-hold<durationUs)sceKernelUsleep(1000);
        pthread_mutex_lock(&mutex);bool ok=!failed && !stop && frames==accepted;pauseRequested=false;pthread_mutex_unlock(&mutex);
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
        pthread_mutex_lock(&mutex);ending=true;if(!drain || !started) stop=true;pthread_cond_broadcast(&spaceAvailable);pthread_mutex_unlock(&mutex);
        if(started){pthread_join(thread,nullptr);started=false;}
        int rc=timedSink && !nativePortHeld?0:sceAudioOutClose(port);port=-1;bool ok=!failed && rc==0;
        log("media_sample_clock_result enabled=%d wait_us=%llu",sampleClock,(unsigned long long)sampleClockWaitUs);
        log("media_pcm_result ok=%d frames=%llu starvation_events=%llu close_rc=0x%08x queue_highwater=%u empty_total_us=%llu empty_max_us=%llu empty_over_25ms=%llu",ok,(unsigned long long)frames,(unsigned long long)underruns,(unsigned)rc,highwater,(unsigned long long)emptyUs,(unsigned long long)maxEmptyUs,(unsigned long long)longEmpty);return ok;}
};
inline int (*MediaControlPoll)(void*,MediaPcm&,Log,uint64_t)=nullptr;
inline void* MediaControlContext=nullptr;
struct MediaConsumer {
    NativePresenter& presenter;MediaPcm& audio;Log log;uint64_t (*clockUs)();
    int64_t pts[64]{};unsigned head=0,count=0;uint64_t pictures=0;bool suppressPresentation=false;unsigned pauseAfterPictures=0;bool pauseDone=false,requestedStop=false;int64_t seekStartUs=-1;uint64_t prerollPictures=0;bool seekAudioReady=false;
    bool enqueue(int64_t value){if(count==64) return false;pts[(head+count++)%64]=value;return true;}
    static bool consume(void* p,const SceVideodec2OutputInfo& out){return static_cast<MediaConsumer*>(p)->frame(out);}
    bool frame(const SceVideodec2OutputInfo& out){
        if(!count)return false;
        if(seekStartUs>=0 && pts[head]<0){head=(head+1)%64;--count;++prerollPictures;return true;}
        if(seekStartUs>=0 && !seekAudioReady){if(pts[head]>25000){log("seek_first_display_too_late relative_us=%lld",(long long)pts[head]);return false;}
            if(!audio.prebuffer(3,2000000))return false;seekAudioReady=true;
            log("seek_first_display source_us=%lld relative_us=%lld preroll_pictures=%llu",(long long)(seekStartUs+pts[head]),(long long)pts[head],(unsigned long long)prerollPictures);}
        if(!audio.start())return false;
        uint64_t limit=clockUs()+2000000,origin=0;while(!(origin=audio.first()) && clockUs()<limit) sceKernelUsleep(500);
        if(!origin) return false;
        if(MediaControlPoll){int action=MediaControlPoll(MediaControlContext,audio,log,pictures);if(action){requestedStop=action==1;return false;}}
        if(pauseAfterPictures && !pauseDone && pictures>=pauseAfterPictures){pauseDone=true;if(!audio.pauseFor(2000000))return false;}
        int64_t timestamp=pts[head];head=(head+1)%64;--count;
        uint64_t target=0;if(!audio.videoTarget(static_cast<uint64_t>(timestamp<0?0:timestamp),target))return false;
        presenter.setTarget(target);
        bool ok=suppressPresentation || presenter.frame(out);if(ok) ++pictures;return ok;
    }
};
inline int mediaRead(void* opaque,uint8_t* bytes,int count){size_t n=fread(bytes,1,count,static_cast<FILE*>(opaque));return n?static_cast<int>(n):feof(static_cast<FILE*>(opaque))?AVERROR_EOF:AVERROR(EIO);}
inline int64_t mediaSeek(void* opaque,int64_t offset,int whence){FILE* f=static_cast<FILE*>(opaque);if(whence==AVSEEK_SIZE){off_t at=ftello(f);if(fseeko(f,0,SEEK_END))return -1;off_t size=ftello(f);fseeko(f,at,SEEK_SET);return size;}whence&=~AVSEEK_FORCE;return fseeko(f,offset,whence)?-1:ftello(f);}
inline bool playCompressed(DecoderApi& api,NativePresenter& presenter,Log log,uint64_t (*clockUs)(),const char* path="/app0/fixtures/av-1080.webm"){
    MediaLog=log;log("media_stage=enter");
    auto volatile aligned=&posix_memalign;
    log("media_runtime posix_memalign_present=%d",aligned!=nullptr);
    if(!aligned) return false;

    FILE* file=fopen(path,"rb");if(!file){log("media_file_missing=1");return false;}
    log("media_stage=file_opened enter_av_malloc=1");
    auto* buffer=static_cast<uint8_t*>(av_malloc(65536));log("media_stage=av_malloc present=%d",buffer!=nullptr);
    AVIOContext* io=buffer?avio_alloc_context(buffer,65536,0,file,mediaRead,nullptr,mediaSeek):nullptr;
    log("media_stage=avio present=%d",io!=nullptr);
    AVFormatContext* input=io?avformat_alloc_context():nullptr;AVCodecContext* audioDecoder=nullptr;SwrContext* resampler=nullptr;
    log("media_stage=format_alloc present=%d",input!=nullptr);
    AVPacket* packet=av_packet_alloc();AVFrame* frame=av_frame_alloc();log("media_stage=packet_frame_alloc packet=%d frame=%d",packet!=nullptr,frame!=nullptr);MediaPcm pcm(log,clockUs);DecoderSession decoder(api,timingNoteForMedia,clockUs);
    bool ok=input && packet && frame;int rc=-1,video=-1,audio=-1;uint64_t videoPackets=0,audioSamples=0;
    if(ok){input->pb=io;input->flags|=AVFMT_FLAG_CUSTOM_IO;input->probesize=512*1024;input->max_analyze_duration=1000000;input->codec_whitelist=av_strdup("opus");log("media_stage=enter_open_input");rc=avformat_open_input(&input,nullptr,nullptr,nullptr);log("media_stage=open_input rc=%d",rc);ok=rc>=0;}
    if(ok){log("media_stage=enter_stream_info");rc=avformat_find_stream_info(input,nullptr);log("media_stage=stream_info rc=%d",rc);ok=rc>=0;}
    if(ok){video=av_find_best_stream(input,AVMEDIA_TYPE_VIDEO,-1,-1,nullptr,0);audio=av_find_best_stream(input,AVMEDIA_TYPE_AUDIO,-1,-1,nullptr,0);ok=video>=0 && audio>=0;}
    if(ok){auto* v=input->streams[video]->codecpar;ok=v->codec_id==AV_CODEC_ID_VP9 && v->width==1920 && v->height==1080;
        auto* a=input->streams[audio]->codecpar;const AVCodec* codec=avcodec_find_decoder(a->codec_id);audioDecoder=codec?avcodec_alloc_context3(codec):nullptr;
        if(audioDecoder){audioDecoder->thread_count=1;rc=avcodec_parameters_to_context(audioDecoder,a);if(rc>=0)rc=avcodec_open2(audioDecoder,codec,nullptr);}else rc=-1;ok=ok && rc>=0;
        log("media_tracks video=%d audio=%d video_codec=vp9 audio_codec=%s native_video_only=1",video,audio,avcodec_get_name(a->codec_id));}
    if(ok){AVChannelLayout stereo=AV_CHANNEL_LAYOUT_STEREO;rc=swr_alloc_set_opts2(&resampler,&stereo,AV_SAMPLE_FMT_S16,48000,&audioDecoder->ch_layout,audioDecoder->sample_fmt,audioDecoder->sample_rate,0,nullptr);ok=rc>=0 && swr_init(resampler)>=0 && pcm.open() && decoder.open(1920,1080,false);}
    MediaConsumer consumer{presenter,pcm,log,clockUs};presenter.resetMetrics();decoder.setConsumer(MediaConsumer::consume,&consumer);
    auto drainAudio=[&](){for(;;){int got=avcodec_receive_frame(audioDecoder,frame);if(got==AVERROR(EAGAIN)||got==AVERROR_EOF)return true;if(got<0)return false;
        alignas(16) int16_t samples[16384];uint8_t* output[]={reinterpret_cast<uint8_t*>(samples)};
        int n=swr_convert(resampler,output,8192,const_cast<const uint8_t**>(frame->extended_data),frame->nb_samples);av_frame_unref(frame);
        if(n<0 || !pcm.write(samples,static_cast<unsigned>(n)))return false;audioSamples+=n;}};
    while(ok && (rc=av_read_frame(input,packet))>=0){
        if(packet->stream_index==audio) ok=avcodec_send_packet(audioDecoder,packet)>=0 && drainAudio();
        else if(packet->stream_index==video){
            // This controlled fixture has one visible Profile0 frame per packet.
            // Reject hidden/superframes rather than guessing output timestamps.
            AccessUnit units[8]{};unsigned count=0;ok=splitVp9(packet->data,packet->size,units,count) && count==1 && packet->size>0 && (packet->data[0]&0xf0)==0x80 && ((packet->data[0]&8)||(packet->data[0]&2)) && packet->pts!=AV_NOPTS_VALUE;
            if(ok){int64_t pts=av_rescale_q(packet->pts,input->streams[video]->time_base,AVRational{1,1000000});ok=consumer.enqueue(pts);bool got=false;if(ok)ok=decoder.submit(packet->data,packet->size,static_cast<unsigned>(videoPackets++),got);}
        }av_packet_unref(packet);
    }
    if(ok) ok=rc==AVERROR_EOF && avcodec_send_packet(audioDecoder,nullptr)>=0 && drainAudio();
    bool got=false;if(ok)ok=decoder.drain(got) && !consumer.count;
    presenter.report(1920,1080);bool audioOk=pcm.finish(ok),decoderOk=decoder.close();
    ok=ok && audioOk && decoderOk && consumer.pictures==720 && videoPackets==720 && audioSamples>570000 && audioSamples<580000;
    log("compressed_media_result ok=%d packets=%llu pictures=%llu audio_samples=%llu read_rc=%d software_video_decode=0",ok,(unsigned long long)videoPackets,(unsigned long long)consumer.pictures,(unsigned long long)audioSamples,rc);
    swr_free(&resampler);avcodec_free_context(&audioDecoder);av_packet_free(&packet);av_frame_free(&frame);avformat_close_input(&input);
    if(io){av_freep(&io->buffer);avio_context_free(&io);}else av_free(buffer);fclose(file);return ok;
}
}
