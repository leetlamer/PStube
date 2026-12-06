#include <initializer_list>
#define main mediaUnitMain
#include "media_test.cpp"
#undef main

// Reproduce a synchronous network read by withholding the producer's next block.
static void exerciseDelay(unsigned capacity,unsigned delayUs,bool expectStarvation){
    MediaPcm pcm(log,timer);
    pcm.configureSampleClock(true);
    assert(pcm.configureCapacity(capacity) && pcm.open());
    int16_t block[2048]{};
    unsigned firstOutput=hostAudioOutputs;
    for(unsigned i=0;i<MediaPcm::StartupReserveBlocks;++i)assert(pcm.write(block,1024));
    assert(pcm.prebuffer(MediaPcm::StartupReserveBlocks,100000) && pcm.start());
    // Fill the same ring the streaming decoder uses. One extra write ensures
    // the consumer has begun before the simulated fetch starts.
    for(unsigned i=0;i<capacity+1-MediaPcm::StartupReserveBlocks;++i)assert(pcm.write(block,1024));
    usleep(delayUs);
    for(unsigned i=0;i<12;++i)assert(pcm.write(block,1024));
    assert(pcm.endInput() && pcm.finish(true));
    unsigned queued=0;
    uint64_t underruns=0;
    pcm.debugMetrics(queued,underruns);
    assert((underruns!=0)==expectStarvation && !queued);
    assert(hostAudioOutputs-firstOutput==capacity+13);
}
int main(){
    assert(nativeWorkerAttributes.prepare());
    for(unsigned delay:{319000u,968000u}){
        exerciseDelay(8,delay,true);
        exerciseDelay(MediaPcm::StreamingReserveBlocks,delay,false);
    }
    MediaPcm tail(log,timer);
    assert(tail.open());
    int16_t block[2048]{};
    assert(tail.write(block,123) && tail.endInput());
    assert(tail.prebuffer(MediaPcm::StartupReserveBlocks,100000) && tail.start() && tail.finish(true));
    MediaPcm paused(log,timer);
    paused.configureSampleClock(true);
    assert(paused.configureCapacity(MediaPcm::StreamingReserveBlocks) && paused.open());
    for(unsigned i=0;i<8;++i)assert(paused.write(block,1024));
    assert(paused.start() && paused.requestPause(true));
    uint64_t accepted=0;
    for(unsigned i=0;i<2000 && !paused.pauseStatus(accepted);++i)usleep(500);
    assert(paused.pauseStatus(accepted));
    unsigned ms=0;uint64_t underruns=0;
    paused.debugMetrics(ms,underruns);
    unsigned queued=(ms*48+1023)/1024;
    for(unsigned i=queued;i<MediaPcm::StreamingReserveBlocks;++i)assert(paused.write(block,1024));
    struct Writer{MediaPcm& pcm;std::atomic<bool> entered{false},done{false};bool result=true;} writer{paused};
    pthread_t thread;
    assert(!pthread_create(&thread,nullptr,+[](void* arg)->void*{
        auto& w=*static_cast<Writer*>(arg);int16_t samples[2048]{};
        w.entered=true;w.result=w.pcm.write(samples,1024);w.done=true;return nullptr;
    },&writer));
    while(!writer.entered)usleep(500);
    usleep(40000);assert(!writer.done);
    paused.cancel();pthread_join(thread,nullptr);
    assert(!writer.result && paused.finish(false));
    puts("PASS: cancellation releases producer blocked on full paused ring");
    puts("PASS: both measured fetch delays starve the old reserve and play every block with the new reserve; short tail drains");
}
