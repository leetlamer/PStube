#include <algorithm>
#include <atomic>
#include <cassert>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <pthread.h>
#include <thread>
namespace pstube_native {
using Log=void(*)(const char*,...);
static void quiet(const char*,...){}
static void sceKernelUsleep(unsigned){std::this_thread::yield();}
struct DirectBlock{void* address=nullptr;size_t size=0;int64_t offset=-1;};
struct DecoderApi {
    int directLimit(){return 0;}
    int allocateDirect(int,int,size_t,int,int,int64_t* offset){*offset=0;return 0;}
    int mapDirect(void** ptr,size_t size,int,int,int64_t,int){*ptr=malloc(size);return *ptr?0:-1;}
    int unmap(void* ptr,size_t){free(ptr);return 0;}
    int releaseDirect(int64_t,size_t){return 0;}
};
struct HttpRangeReader {
    bool denied=false;
    void cancel(){}
    bool healthy()const{return !denied;}
    bool videoRangeDenied()const{return denied;}
};
static bool MediaSerializeAudioParser=false,MediaSerializeVideoAudio=false;
static unsigned MediaParserWaiters=0;
static pthread_mutex_t MediaAudioParserMutex=PTHREAD_MUTEX_INITIALIZER,MediaVideoAudioMutex=PTHREAD_MUTEX_INITIALIZER;
constexpr int AVERROR_EOF=-10;
constexpr int64_t AV_NOPTS_VALUE=-1;
struct AVRational{int n,d;};
struct AVStream{AVRational time_base;};
struct AVFormatContext{AVStream** streams;};
struct AVPacket{int stream_index=0;int64_t pts=0;uint8_t* data=nullptr;int size=0;};
static int av_read_frame(AVFormatContext*,AVPacket*){return -1;}
static void av_packet_unref(AVPacket*){}
static int64_t av_rescale_q(int64_t pts,AVRational,AVRational){return pts;}
static uint64_t tick(){static uint64_t n=0;return ++n;}
}
#include "../experimental/native-decoder/video_packet_stream.h"
int main(){
    using namespace pstube_native;
    assert(nativeWorkerAttributes.prepare());
    for(bool denied:{false,true})for(bool cancel:{false,true}){
        DecoderApi api;
        HttpRangeReader reader{denied};
        AVPacket packet;
        VideoPacketStream stream(api,quiet,reader,nullptr,&packet,0,tick);
        stream.allowDeniedTail();
        assert(stream.open());
        for(uint8_t x:{1,2,3})assert(stream.push(&x,1,x*1000));
        assert(stream.start());
        // Wait until demux fails. Requesting four packets cannot be satisfied.
        assert(stream.prebuffer(4)==denied);
        if(denied && !cancel){
            const uint8_t* data=nullptr;
            size_t size=0;
            int64_t pts=-1;
            for(unsigned x=1;x<=3;++x){
                assert(stream.front(data,size,pts) && size==1 && *data==x && pts==x*1000);
                stream.pop();
            }
            assert(!stream.front(data,size,pts) && !stream.cleanEnd());
        }
        assert(stream.finish()==(denied && cancel));
        assert(stream.close());
    }
}
