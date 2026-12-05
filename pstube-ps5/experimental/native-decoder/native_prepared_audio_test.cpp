extern "C" {
#include <libavformat/avformat.h>
#include <libavcodec/avcodec.h>
#include <libswresample/swresample.h>
}
#include <cassert>
#include <cstdio>
#include <cstdarg>
namespace pstube_native {
using Log=void(*)(const char*,...);
class HttpRangeReader {FILE* file;public:explicit HttpRangeReader(const char* path):file(fopen(path,"rb")){assert(file);}~HttpRangeReader(){fclose(file);}static int avRead(void* p,uint8_t* data,int n){auto& r=*static_cast<HttpRangeReader*>(p);size_t got=fread(data,1,n,r.file);return got?int(got):AVERROR_EOF;}static int64_t avSeek(void* p,int64_t n,int whence){auto* f=static_cast<HttpRangeReader*>(p)->file;if(whence==AVSEEK_SIZE){auto at=ftello(f);fseeko(f,0,SEEK_END);auto size=ftello(f);fseeko(f,at,SEEK_SET);return size;}return fseeko(f,n,whence&~AVSEEK_FORCE)?-1:ftello(f);}};
static void trace(const char* f,...){va_list a;va_start(a,f);vprintf(f,a);puts("");va_end(a);}
}
#include "native_prepared_audio.h"
int main(int argc,char** argv){assert(argc==4);using namespace pstube_native;for(int i=1;i<3;++i){HttpRangeReader reader(argv[i]);YouTubeAudioResources ready;assert(ready.open(reader,trace));unsigned samples=0;for(unsigned n=0;n<100 && !samples;++n){assert(av_read_frame(ready.format,ready.packet)>=0);if(ready.packet->stream_index==ready.track){assert(avcodec_send_packet(ready.codec,ready.packet)>=0);while(avcodec_receive_frame(ready.codec,ready.frame)>=0){int16_t pcm[8192*2];uint8_t* output[]={reinterpret_cast<uint8_t*>(pcm)};int got=swr_convert(ready.resampler,output,8192,const_cast<const uint8_t**>(ready.frame->extended_data),ready.frame->nb_samples);assert(got>0);samples+=got;av_frame_unref(ready.frame);}}av_packet_unref(ready.packet);}assert(samples);}HttpRangeReader invalid(argv[3]);{YouTubeAudioResources failed;assert(!failed.open(invalid,trace));}puts("PASS: preallocated AAC/Opus demux/codec/resampler resources decode PCM and clean up invalid input");}
