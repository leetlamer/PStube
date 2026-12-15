#pragma once
namespace pstube_native {
struct YouTubeAudioResources {
    AVIOContext* io=nullptr;AVFormatContext* format=nullptr;AVCodecContext* codec=nullptr;SwrContext* resampler=nullptr;AVPacket* packet=nullptr;AVFrame* frame=nullptr;int track=-1;
    bool open(HttpRangeReader& reader,Log log){auto* bytes=static_cast<uint8_t*>(av_malloc(65536));io=bytes?avio_alloc_context(bytes,65536,0,&reader,HttpRangeReader::avRead,nullptr,reader.isSegmented()?nullptr:HttpRangeReader::avSeek):nullptr;if(!io){av_free(bytes);return false;}format=avformat_alloc_context();packet=av_packet_alloc();frame=av_frame_alloc();if(!format || !packet || !frame)return false;
        io->seekable=reader.isSegmented()?0:AVIO_SEEKABLE_NORMAL;format->pb=io;format->flags|=AVFMT_FLAG_CUSTOM_IO;int rc=avformat_open_input(&format,nullptr,nullptr,nullptr);log("youtube_audio_prepare_format rc=%d owner=ui before_decoder=1",rc);if(rc<0)return false;track=av_find_best_stream(format,AVMEDIA_TYPE_AUDIO,-1,-1,nullptr,0);if(track<0)return false;auto id=format->streams[track]->codecpar->codec_id;if(id!=AV_CODEC_ID_OPUS && id!=AV_CODEC_ID_AAC)return false;
        const AVCodec* implementation=avcodec_find_decoder(id);codec=avcodec_alloc_context3(implementation);rc=codec?avcodec_parameters_to_context(codec,format->streams[track]->codecpar):AVERROR(ENOMEM);if(rc>=0)rc=avcodec_open2(codec,implementation,nullptr);log("youtube_audio_prepare_codec rc=%d codec=%s before_decoder=1",rc,id==AV_CODEC_ID_AAC?"aac":"opus");if(rc<0)return false;
        AVChannelLayout stereo=AV_CHANNEL_LAYOUT_STEREO;rc=swr_alloc_set_opts2(&resampler,&stereo,AV_SAMPLE_FMT_S16,48000,&codec->ch_layout,codec->sample_fmt,codec->sample_rate,0,nullptr);if(rc>=0)rc=swr_init(resampler);log("youtube_audio_prepare_resampler rc=%d before_decoder=1",rc);return rc>=0;
    }
    ~YouTubeAudioResources(){swr_free(&resampler);av_frame_free(&frame);av_packet_free(&packet);avcodec_free_context(&codec);avformat_close_input(&format);if(io){av_freep(&io->buffer);avio_context_free(&io);}}
};
}
