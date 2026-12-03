#define main streamUnitMain
#include "https_stream_test.cpp"
#undef main
extern "C" {
#include <libavformat/avformat.h>
}
int main(int argc,char** argv){
    assert(argc==2 || argc==3);zipPath=argv[1];HttpStream stream(log,timer);configure(stream);if(argc==3)stream.enableStallTest();assert(stream.start("https://mock/fixture"));
    auto* buffer=static_cast<uint8_t*>(av_malloc(65536));assert(buffer);
    AVIOContext* io=avio_alloc_context(buffer,65536,0,&stream,HttpStream::avRead,nullptr,HttpStream::avSeek);assert(io);io->seekable=0;
    AVFormatContext* format=avformat_alloc_context();assert(format);format->pb=io;format->flags|=AVFMT_FLAG_CUSTOM_IO;
    format->probesize=512*1024;format->max_analyze_duration=1000000;
    assert(avformat_open_input(&format,nullptr,nullptr,nullptr)>=0);assert(avformat_find_stream_info(format,nullptr)>=0);
    AVPacket* packet=av_packet_alloc();unsigned videos=0,audios=0;int rc;
    while((rc=av_read_frame(format,packet))>=0){if(format->streams[packet->stream_index]->codecpar->codec_type==AVMEDIA_TYPE_VIDEO)++videos;else ++audios;av_packet_unref(packet);}
    assert(rc==AVERROR_EOF && videos==720 && audios>590);assert(stream.finish(false));
    av_packet_free(&packet);avformat_close_input(&format);av_freep(&io->buffer);avio_context_free(&io);
    printf("PASS: incremental HTTPS fixture through actual FFmpeg parser: video=%u audio=%u\n",videos,audios);
}
