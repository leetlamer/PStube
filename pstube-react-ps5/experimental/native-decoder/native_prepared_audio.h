#pragma once
#include "live_input_probe.h"
#include "audio_index_storage.h"
#include <memory>
namespace pstube_native {

// A failed demux read can already have consumed a packet. Reopen via the normal
// seek path only after the old session has shut down, at most once per selection.
struct AudioReadRecovery {
    bool used=false;
    bool take(int readError,bool stopped,bool closed,int64_t lastPresented,int64_t& position){
        if(used || readError!=AVERROR(ENOMEM) || stopped || !closed || lastPresented<0)return false;
        position=lastPresented;
        used=true;
        return true;
    }
};

struct YouTubeAudioResources {
    AVIOContext* io=nullptr;
    AVFormatContext* format=nullptr;
    AVCodecContext* codec=nullptr;
    SwrContext* resampler=nullptr;
    AVPacket* packet=nullptr;
    AVFrame* frame=nullptr;
    int track=-1;
    int openError=0;
    AudioIndexStats indexStats;
    bool directMp4=false,packetReady=false;
    uint64_t firstSample=0;

    int readPacket(){
        if(packetReady){packetReady=false;return 0;}
        AudioIndexScope scope(directMp4?&indexStats:nullptr);
        return av_read_frame(format,packet);
    }

    bool open(HttpRangeReader& reader,Log log,int bufferBytes=65536){
        // Direct audio is already primed. Detect MP4/WebM without FFmpeg
        // allocating a second, growable probe buffer and rewinding it.
        int score=0;
        const auto* input=reader.isSegmented()?nullptr:probeLiveInput(reader,score);
        if(input && !strstr(input->name,"mov") && !strstr(input->name,"matroska"))input=nullptr;
        auto* bytes=static_cast<uint8_t*>(av_malloc(bufferBytes));
        io=bytes?avio_alloc_context(bytes,bufferBytes,0,&reader,HttpRangeReader::avRead,nullptr,
                                    reader.isSegmented()?nullptr:HttpRangeReader::avSeek):nullptr;
        if(!io){av_free(bytes);openError=AVERROR(ENOMEM);return false;}
        format=avformat_alloc_context();
        packet=av_packet_alloc();
        frame=av_frame_alloc();
        if(!format || !packet || !frame){openError=AVERROR(ENOMEM);return false;}
        io->seekable=reader.isSegmented()?0:AVIO_SEEKABLE_NORMAL;
        format->pb=io;
        format->flags|=AVFMT_FLAG_CUSTOM_IO;
        directMp4=input && strstr(input->name,"mov");
        {
            AudioIndexScope scope(directMp4?&indexStats:nullptr);
            openError=avformat_open_input(&format,nullptr,input,nullptr);
        }
        log("youtube_audio_prepare_format rc=%d owner=ui before_decoder=1 probe=%s score=%d buffer=%d",
            openError,input?input->name:"auto",score,bufferBytes);
        if(openError<0)return false;
        track=av_find_best_stream(format,AVMEDIA_TYPE_AUDIO,-1,-1,nullptr,0);
        if(track<0)return false;
        auto id=format->streams[track]->codecpar->codec_id;
        if(id!=AV_CODEC_ID_OPUS && id!=AV_CODEC_ID_AAC)return false;
        const AVCodec* implementation=avcodec_find_decoder(id);
        codec=avcodec_alloc_context3(implementation);
        int rc=codec?avcodec_parameters_to_context(codec,format->streams[track]->codecpar):AVERROR(ENOMEM);
        if(rc>=0)rc=avcodec_open2(codec,implementation,nullptr);
        log("youtube_audio_prepare_codec rc=%d codec=%s before_decoder=1",rc,id==AV_CODEC_ID_AAC?"aac":"opus");
        if(rc<0)return false;
        AVChannelLayout stereo=AV_CHANNEL_LAYOUT_STEREO;
        rc=swr_alloc_set_opts2(&resampler,&stereo,AV_SAMPLE_FMT_S16,48000,
                               &codec->ch_layout,codec->sample_fmt,codec->sample_rate,0,nullptr);
        if(rc>=0)rc=swr_init(resampler);
        log("youtube_audio_prepare_resampler rc=%d before_decoder=1",rc);
        return rc>=0;
    }
    ~YouTubeAudioResources(){swr_free(&resampler);av_frame_free(&frame);av_packet_free(&packet);avcodec_free_context(&codec);avformat_close_input(&format);if(io){av_freep(&io->buffer);avio_context_free(&io);}}
};

inline bool prepareAudioDecoder(std::unique_ptr<YouTubeAudioResources>& decoder,HttpRangeReader& reader,Log log){
    decoder.reset(new YouTubeAudioResources);
    if(decoder->open(reader,log))return true;
    if(decoder->openError!=AVERROR(ENOMEM) || reader.isSegmented() || !reader.healthy())return false;
    decoder.reset();
    if(reader.seek(0,SEEK_SET)!=0)return false;
    log("youtube_audio_open_retry reason=memory buffer=16384");
    decoder.reset(new YouTubeAudioResources);
    return decoder->open(reader,log,16384);
}

// For long direct AAC resumes, seek before starting either producer. Keep a
// preroll for AAC overlap and resampling. The exact video anchor is known later.
inline bool resumeLongAudio(std::unique_ptr<YouTubeAudioResources>& decoder,HttpRangeReader& reader,
                            int64_t startUs,Log log){
    if(startUs<45000000 || reader.isSegmented() || !decoder->directMp4 ||
       decoder->format->nb_streams!=1 || decoder->codec->codec_id!=AV_CODEC_ID_AAC)return true;
    auto* stream=decoder->format->streams[decoder->track];
    if((stream->start_time!=0 && stream->start_time!=AV_NOPTS_VALUE) ||
       stream->time_base.num<=0 || stream->time_base.den<=0)return true;
    const int64_t before=av_rescale_q(startUs-2000000,AVRational{1,1000000},stream->time_base);
    const int64_t target=av_rescale_q(startUs,AVRational{1,1000000},AVRational{1,48000});
    if(before<=0 || target<=0)return true;
    int rc;
    {
        AudioIndexScope scope(&decoder->indexStats);
        rc=av_seek_frame(decoder->format,decoder->track,before,AVSEEK_FLAG_BACKWARD);
    }
    if(rc>=0)rc=decoder->readPacket();
    const auto* packet=decoder->packet;
    if(rc>=0 && packet->stream_index==decoder->track && packet->pts>=0){
        const int64_t first=av_rescale_q(packet->pts,stream->time_base,AVRational{1,48000});
        if(first>=target-20*48000 && first<=target-48000){
            decoder->firstSample=uint64_t(first);
            decoder->packetReady=true;
            log("youtube_audio_resume first_frame=%lld preroll_frames=%lld",(long long)first,(long long)(target-first));
            return true;
        }
    }
    // A failed or inaccurate seek can leave the demuxer at any position.
    log("youtube_audio_resume fallback=1 rc=%d",rc);
    decoder.reset();
    return reader.healthy() && reader.seek(0,SEEK_SET)==0 && prepareAudioDecoder(decoder,reader,log);
}
}
