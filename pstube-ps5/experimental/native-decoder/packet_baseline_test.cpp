// Independent sequential demux oracle for the threaded packet handoff test.
extern "C" {
#include <libavformat/avformat.h>
#include <libavutil/mathematics.h>
}
#include <cassert>
#include <cstdint>
#include <cstdio>
int main(int argc,char** argv){assert(argc==2);AVFormatContext* format=nullptr;assert(avformat_open_input(&format,argv[1],nullptr,nullptr)>=0);
    int track=av_find_best_stream(format,AVMEDIA_TYPE_VIDEO,-1,-1,nullptr,0);assert(track>=0);AVPacket* packet=av_packet_alloc();assert(packet);unsigned count=0;
    while(count<32 && av_read_frame(format,packet)>=0){if(packet->stream_index==track){assert(packet->pts!=AV_NOPTS_VALUE && packet->size>0);uint64_t hash=1469598103934665603ull;
        for(int i=0;i<packet->size;++i){hash^=packet->data[i];hash*=1099511628211ull;}
        auto pts=av_rescale_q(packet->pts,format->streams[track]->time_base,AVRational{1,1000000});
        printf("%u %lld %d %016llx\n",count++,(long long)pts,packet->size,(unsigned long long)hash);}av_packet_unref(packet);}
    assert(count==32);av_packet_free(&packet);avformat_close_input(&format);
}
