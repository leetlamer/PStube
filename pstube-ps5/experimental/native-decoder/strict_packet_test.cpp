extern "C" {
#include <libavformat/avformat.h>
}
static bool injectDrop=true;static unsigned seenVideo=0;static bool dropped=false,observedGap=false;
static int fixtureRead(AVFormatContext* input,AVPacket* packet){
    int rc=av_read_frame(input,packet);
    if(rc>=0 && input->streams[packet->stream_index]->codecpar->codec_type==AVMEDIA_TYPE_VIDEO && ++seenVideo==12 && injectDrop){
        av_packet_unref(packet);dropped=true;return av_read_frame(input,packet);
    }
    return rc;
}
#define av_read_frame fixtureRead
#define PSTUBE_NATIVE_BUFFERED
#define main mediaUnitMain
#include "media_test.cpp"
#undef main
#undef av_read_frame
static void testLog(const char* format,...){if(strstr(format,"strict_fixture_gap"))observedGap=true;}
int main(int argc,char** argv){
    assert(argc==2 || argc==3);injectDrop=argc==2;DecoderApi a{};a.queryCompute=queryCompute;a.allocateQueue=queue;a.releaseQueue=freeQueue;a.queryDecoder=query;a.createDecoder=create;a.deleteDecoder=destroy;a.reset=reset;a.decode=decode;a.flush=flush;a.directLimit=limit;a.allocateDirect=alloc;a.mapDirect=map;a.releaseDirect=release;a.unmap=unmap;a.mapFlexible=flex;a.releaseFlexible=freeFlex;
    NativePresenter presenter;bool ok=playBuffered(a,presenter,testLog,timer,argv[1],nullptr,9,1920,1080,4,false,false,true);
    assert(active==0);if(injectDrop)assert(!ok && dropped && observedGap);else assert(ok && !dropped && !observedGap);puts("PASS: missing fixture packet rejected with cleanup before broken reference chain submission");
}
