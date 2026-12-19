#pragma once
#include "native_worker_attributes.h"
extern "C" {
#include <libavformat/avformat.h>
#include <libavcodec/avcodec.h>
#include <libswresample/swresample.h>
}
#include <pthread.h>
#include "allocation_audit.h"
#include "media_pcm.h"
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
