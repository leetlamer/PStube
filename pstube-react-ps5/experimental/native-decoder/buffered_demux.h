#pragma once
#include <atomic>
namespace pstube_native {
class BufferedDemux {
    AVFormatContext* input;AVCodecContext* audio;SwrContext* resampler;MediaPcm& pcm;
    int videoTrack,audioTrack;Log log;uint64_t (*clockUs)();unsigned jitterUs;
    pthread_mutex_t mutex=PTHREAD_MUTEX_INITIALIZER;pthread_t thread{};bool started=false;
    std::atomic<bool> stop{false},failed{false},done{false};
    AVPacket slots[128]{};unsigned head=0,count=0,highwater=0;
    size_t bytes=0,peakBytes=0;uint64_t samples=0,packets=0,jitters=0;int readResult=0;uint64_t videoRead=0,audioRead=0;int64_t firstVideo=AV_NOPTS_VALUE,lastVideo=AV_NOPTS_VALUE;
    int64_t seekStartUs=-1;uint64_t trimmedSamples=0;bool strictPts=false;unsigned packetCapacity=32;size_t byteCap=4u*1024*1024;
    static void* entry(void* p){static_cast<BufferedDemux*>(p)->work();return nullptr;}
    bool push(const AVPacket* packet){if(packet->size<=0 || size_t(packet->size)>byteCap)return false;
        uint64_t until=clockUs()+5000000;
        while(!stop.load() && !pcm.unhealthy()){
            pthread_mutex_lock(&mutex);
            if(count<packetCapacity && bytes+size_t(packet->size)<=byteCap){int rc=av_packet_ref(&slots[(head+count)%packetCapacity],packet);
                if(rc>=0){++count;bytes+=packet->size;if(count>highwater)highwater=count;if(bytes>peakBytes)peakBytes=bytes;}
                pthread_mutex_unlock(&mutex);return rc>=0;}
            pthread_mutex_unlock(&mutex);if(pcm.isPaused())until=clockUs()+5000000;if(clockUs()>=until)return false;sceKernelUsleep(500);
        }return false;
    }
    uint64_t unreadHash(){uint64_t h=1469598103934665603ull;for(auto* p=input->pb->buf_ptr;p<input->pb->buf_end;++p){h^=*p;h*=1099511628211ull;}return h;}
    uint64_t invariantChecks=0;
    bool drainAudio(AVFrame* frame){for(;;){int rc=avcodec_receive_frame(audio,frame);if(rc==AVERROR(EAGAIN)||rc==AVERROR_EOF)return true;if(rc<0)return false;
        auto* io=input->pb;auto* savedPointer=io->buf_ptr;auto* savedEnd=io->buf_end;int64_t savedPosition=io->pos;uint64_t savedHash=unreadHash();
        alignas(16) int16_t converted[16384];uint8_t* output[]={reinterpret_cast<uint8_t*>(converted)};
        int64_t audioStart=frame->pts==AV_NOPTS_VALUE?AV_NOPTS_VALUE:av_rescale_q(frame->pts,input->streams[audioTrack]->time_base,AVRational{1,1000000});
        int n=swr_convert(resampler,output,8192,const_cast<const uint8_t**>(frame->extended_data),frame->nb_samples);av_frame_unref(frame);
        if(n<0)return false;unsigned trim=0;
        if(seekStartUs>=0){if(audioStart==AV_NOPTS_VALUE){log("seek_audio_missing_pts=1");return false;}
            if(audioStart<seekStartUs){int64_t wanted=av_rescale_rnd(seekStartUs-audioStart,48000,1000000,AV_ROUND_UP);trim=static_cast<unsigned>(wanted>n?n:wanted);trimmedSamples+=trim;}}
        if(n>static_cast<int>(trim) && !pcm.write(converted+trim*2,static_cast<unsigned>(n)-trim))return false;samples+=n-trim;++invariantChecks;
        if(io->buf_ptr!=savedPointer || io->buf_end!=savedEnd || io->pos!=savedPosition || unreadHash()!=savedHash){log("demux_avio_changed_during_audio=1 checks=%llu",(unsigned long long)invariantChecks);return false;}
    }}
    uint64_t parserLockWaitUs=0;
    int readPacket(AVPacket* packet){if(!MediaSerializeAudioParser)return av_read_frame(input,packet);
        uint64_t begin=clockUs();if(MediaFairAudioParser)++MediaParserWaiters;pthread_mutex_lock(&MediaAudioParserMutex);if(MediaFairAudioParser)--MediaParserWaiters;parserLockWaitUs+=clockUs()-begin;
        int rc=av_read_frame(input,packet);pthread_mutex_unlock(&MediaAudioParserMutex);return rc;}
    void work(){AVPacket* packet=av_packet_alloc();AVFrame* frame=av_frame_alloc();bool ok=packet && frame;
        while(ok && !stop.load() && (readResult=readPacket(packet))>=0){
            if(jitterUs && ++packets%64==0){++jitters;sceKernelUsleep(jitterUs);}
            if(packet->stream_index==audioTrack){++audioRead;ok=avcodec_send_packet(audio,packet)>=0 && drainAudio(frame);}
            else if(packet->stream_index==videoTrack){++videoRead;if(firstVideo==AV_NOPTS_VALUE){firstVideo=packet->pts;
                if(seekStartUs>=0){log("seek_first_packet pts=%lld keyframe=%d",(long long)packet->pts,(packet->flags&AV_PKT_FLAG_KEY)!=0);if(!(packet->flags&AV_PKT_FLAG_KEY)){ok=false;av_packet_unref(packet);break;}}}
                bool gap=false;if(lastVideo!=AV_NOPTS_VALUE){int64_t delta=packet->pts-lastVideo;int64_t us=av_rescale_q(delta,input->streams[videoTrack]->time_base,AVRational{1,1000000});gap=delta>34 || (strictPts && (packet->pts==AV_NOPTS_VALUE || us<=0 || us>25000));}
                if(gap){log("demux_video_gap previous_pts=%lld next_pts=%lld packet_pos=%lld io_pos=%lld strict_fixture=%d",(long long)lastVideo,(long long)packet->pts,(long long)packet->pos,(long long)avio_tell(input->pb),strictPts);reportAllocationAudit(log,"packet_gap");}
                lastVideo=packet->pts;ok=!(strictPts && gap) && push(packet);
                if(strictPts && gap)log("strict_fixture_gap stopped_before_native_submission=1");
                if(videoRead==1 || videoRead%120==0)log("demux_packet_progress video=%llu audio=%llu pts=%lld io_pos=%lld",(unsigned long long)videoRead,(unsigned long long)audioRead,(long long)packet->pts,(long long)avio_tell(input->pb));}
            av_packet_unref(packet);
        }
        if(ok && !stop.load())ok=readResult==AVERROR_EOF && avcodec_send_packet(audio,nullptr)>=0 && drainAudio(frame) && pcm.endInput();
        failed=!ok && !stop.load();av_packet_free(&packet);av_frame_free(&frame);done=true;
    }
public:
    BufferedDemux(AVFormatContext* f,AVCodecContext* a,SwrContext* s,MediaPcm& p,int v,int at,Log l,uint64_t (*timer)(),unsigned jitter,bool deepBuffer=false,bool strictFixturePts=false,bool leanBuffer=false,int64_t seekUs=-1):
        input(f),audio(a),resampler(s),pcm(p),videoTrack(v),audioTrack(at),log(l),clockUs(timer),jitterUs(jitter){strictPts=strictFixturePts;seekStartUs=seekUs;if(deepBuffer){packetCapacity=128;byteCap=8u*1024*1024;}if(leanBuffer){packetCapacity=8;byteCap=1024*1024;}}
    ~BufferedDemux(){finish(true);for(auto& slot:slots)av_packet_unref(&slot);pthread_mutex_destroy(&mutex);}
    bool start(){pthread_attr_t attr;int rc=pthread_attr_init(&attr);if(!rc){rc=pthread_attr_setstacksize(&attr,2*1024*1024);if(!rc)rc=pthread_create(&thread,&attr,entry,this);pthread_attr_destroy(&attr);}started=rc==0;log("buffered_demux_start rc=%d video_packet_cap=%u byte_cap=%zu jitter_us=%u",rc,packetCapacity,byteCap,jitterUs);return started;}
    int next(AVPacket* packet){uint64_t until=clockUs()+5000000;
        for(;;){pthread_mutex_lock(&mutex);
            if(count){av_packet_move_ref(packet,&slots[head]);head=(head+1)%packetCapacity;--count;bytes-=packet->size;pthread_mutex_unlock(&mutex);return 1;}
            pthread_mutex_unlock(&mutex);if(failed.load() || pcm.unhealthy())return -1;if(done.load())return 0;
            if(clockUs()>=until){log("buffered_video_read_timeout=1");return -1;}sceKernelUsleep(500);
        }
    }
    bool finish(bool cancel,void (*cancelInput)(void*)=nullptr,void* cancelContext=nullptr){if(!started)return !failed.load();if(cancel){stop=true;pcm.cancel();if(cancelInput)cancelInput(cancelContext);}pthread_join(thread,nullptr);started=false;
        log("media_parser_lock_wait_us=%llu",(unsigned long long)parserLockWaitUs);
        log("seek_audio_trim samples=%llu",(unsigned long long)trimmedSamples);
        log("demux_avio_invariant_checks=%llu",(unsigned long long)invariantChecks);
        log("demux_packet_totals video=%llu audio=%llu first_video_pts=%lld last_video_pts=%lld",(unsigned long long)videoRead,(unsigned long long)audioRead,(long long)firstVideo,(long long)lastVideo);
        log("buffered_demux_result ok=%d cancelled=%d audio_samples=%llu read_rc=%d video_queue_peak=%u video_bytes_peak=%zu injected_delays=%llu jitter_us=%u",!failed.load(),cancel,(unsigned long long)samples,readResult,highwater,peakBytes,(unsigned long long)jitters,jitterUs);return !failed.load();}
    uint64_t audioSamples() const{return samples;} // Read only after join.
};
}
