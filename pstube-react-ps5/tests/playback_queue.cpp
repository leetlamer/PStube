// Reuse the published SDK mocks from the sibling project.
#include <atomic>
#include <chrono>
#include <thread>
#include <unistd.h>
#define main originalSessionTest
#include "session_test.cpp"
#undef main
namespace pstube_native {
static int sceKernelUsleep(unsigned usec){return usleep(usec);}
struct VideoPacketStream {
    uint8_t packet[2]={0x82,0};
    int64_t pts=0;
    bool front(const uint8_t*& data,size_t& bytes,int64_t& timestamp){
        data=packet;bytes=sizeof(packet);timestamp=pts;return true;
    }
    void pop(){pts+=16667;}
    bool cleanEnd(){return false;}
    void finish(){}
};
inline bool vp9Shown(const AccessUnit& unit,bool& shown){shown=unit.bytes[0]==0x82;return shown;}
}
#include "decode_ahead.h"
static uint64_t clockMicros(){
    using namespace std::chrono;
    return duration_cast<microseconds>(steady_clock::now().time_since_epoch()).count();
}
static int writePicture(void* d,SceVideodec2InputData* input,SceVideodec2FrameBuffer* fb,SceVideodec2OutputInfo* out){
    int rc=decode(d,input,fb,out);
    memset(fb->buffer,int(input->pts%100),16*16*3/2);
    return rc;
}
int main(){
    assert(nativeWorkerAttributes.prepare());
    for(bool extra:{false,true})for(bool cancel:{false,true}){
        DecoderApi api=functions();api.decode=writePicture;
        VideoPacketStream stream;
        DecodeAhead queue(api,stream,log,clockMicros,16,16,2000);
        assert(queue.configureBuffer(4,3,extra) && queue.setGuardedOutput(true) && queue.setNativePipeline(1));
        assert(queue.open() && queue.start() && queue.waitInitialized() && queue.prebuffer());
        unsigned depth=extra?5:4;
        auto until=clockMicros()+1000000;
        while(queue.readiness(depth)==0 && clockMicros()<until)usleep(50);
        assert(queue.readiness(depth)==1 && queue.readiness(depth+1)==0);
        if(cancel)assert(queue.finishCancelled());
        else{
            for(unsigned i=0;i<2000;++i){
                SceVideodec2OutputInfo frame{};int64_t pts;
                assert(queue.front(frame,pts) && pts==int64_t(i)*16667);
                if(i%5==2)std::this_thread::yield();
                const auto* data=static_cast<const uint8_t*>(frame.buffer);
                assert(data[0]==i%100 && data[383]==i%100);
                queue.pop();
            }
            assert(queue.finish(true) && queue.queued==2000);
        }
        assert(queue.close() && !active && !decoders && !queues);
    }
    puts("PASS: four/five-slot presentation order, frame reuse, cancellation at capacity and teardown");
}
