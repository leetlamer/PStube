#define PSTUBE_YOUTUBE_TEST_INCLUDED
#include "youtube_source_test.cpp"
#undef main
int main(){assert(nativeWorkerAttributes.prepare());DecoderApi a{};a.directLimit=limit;a.allocateDirect=alloc;a.mapDirect=map;a.releaseDirect=release;a.unmap=unmap;
HttpRangeReader reader(log,1);
for(unsigned level=0;level<4;++level){
    const auto& profile=nativeBufferProfile(level);
    VideoPacketStream stream(a,log,reader,nullptr,nullptr,0,timer);
    assert(stream.configurePlayback(profile,60) && stream.open());
    uint8_t byte=1;assert(stream.push(&byte,1,0,true));
    int64_t last=int64_t(profile.seconds)*1000000-1;
    assert(stream.push(&byte,1,last,true) && NativeBufferedVideoUs.load()==last);
    struct WindowTest{VideoPacketStream& stream;int64_t pts;std::atomic<bool> done{false};} job{stream,last+1};
    pthread_t worker;assert(!pthread_create(&worker,nullptr,+[](void* p)->void*{
        auto& job=*static_cast<WindowTest*>(p);uint8_t value=2;
        assert(job.stream.push(&value,1,job.pts,true));job.done=true;return nullptr;
    },&job));
    for(int i=0;i<1000 && !stream.refillReadiness(100);++i)usleep(1000);
    assert(stream.refillReadiness(100)==1 && !job.done && NativeBufferedVideoUs.load()==last);
    stream.pop();pthread_join(worker,nullptr);
    assert(job.done && NativeBufferedVideoUs.load()==last+1);
}
assert(NativeBufferedVideoUs.load()==-1 && nativeBufferProfile(99).seconds==30);
{VideoPacketStream stream(a,log,reader,nullptr,nullptr,0,timer);assert(stream.configureBuffer(16,1024*1024,8u*1024*1024) && stream.open());std::vector<uint8_t> bytes(3u*1024*1024);auto put=[&](unsigned i){memset(bytes.data(),i,bytes.size());assert(stream.push(bytes.data(),bytes.size(),i));};auto get=[&](unsigned i){const uint8_t* out=nullptr;size_t n=0;int64_t pts=-1;assert(stream.front(out,n,pts) && n==bytes.size() && pts==i);for(size_t j=0;j<n;++j)assert(out[j]==i);stream.pop();};for(unsigned i=1;i<=5;++i)put(i);assert(stream.refillReadiness(12)==1);get(1);get(2);put(6);put(7);for(unsigned i=3;i<=7;++i)get(i);assert(stream.close());}assert(active==0);
{VideoPacketStream stream(a,log,reader,nullptr,nullptr,0,timer);assert(stream.configureBuffer(96,2u*1024*1024,8u*1024*1024) && stream.open());std::vector<uint8_t> bytes(2231267,0x63);assert(stream.push(bytes.data(),bytes.size(),0));uint8_t small[97]{};for(unsigned i=1;i<96;++i){memset(small,i,sizeof(small));assert(stream.push(small,sizeof(small),i));}for(unsigned i=0;i<96;++i){const uint8_t* out=nullptr;size_t n=0;int64_t pts=-1;assert(stream.front(out,n,pts) && pts==i);if(!i)assert(n==bytes.size() && !memcmp(out,bytes.data(),n));else{assert(n==sizeof(small));for(size_t j=0;j<n;++j)assert(out[j]==i);}stream.pop();}assert(!stream.push(bytes.data(),8u*1024*1024+1,100));assert(stream.close());}assert(active==0);
{VideoPacketStream stream(a,log,reader,nullptr,nullptr,0,timer);assert(stream.configureBuffer(16,1024*1024,8u*1024*1024) && stream.open());std::vector<uint8_t> bytes(6u*1024*1024,0x26);assert(stream.push(bytes.data(),bytes.size(),1) && stream.push(bytes.data(),bytes.size(),2));struct Pending{VideoPacketStream* stream;std::vector<uint8_t>* bytes;std::atomic<bool> entered{false},done{false};bool result=true;} pending{&stream,&bytes};pthread_t worker;assert(!pthread_create(&worker,nullptr,+[](void* p)->void*{auto& job=*static_cast<Pending*>(p);job.entered=true;job.result=job.stream->push(job.bytes->data(),job.bytes->size(),3);job.done=true;return nullptr;},&pending));while(!pending.entered.load())usleep(100);usleep(10000);assert(!pending.done);assert(stream.finish());pthread_join(worker,nullptr);assert(!pending.result && pending.done && stream.close());}assert(active==0);puts("PASS: packed FIFO wrap/padding, preserved bytes and PTS, 96 packets with oversized keyframe, byte-pressure readiness, byte-full cancellation and direct-memory cleanup");}
