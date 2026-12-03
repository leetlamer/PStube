#include "decoder_session.h"
#include <assert.h>
#include <stdlib.h>
#include <stdio.h>
using namespace pstube_native;
namespace {
int fail=0,active=0,queues=0,decoders=0,calls=0;bool deleteFails=false,queueFails=false;
void log(const char*,...) {}
int consumed=0;bool consume(void*,const SceVideodec2OutputInfo&){++consumed;return true;}
bool reject(void*,const SceVideodec2OutputInfo&){return false;}
uint64_t ticks=0;
uint64_t timer(){ticks+=10000;return ticks;}
int64_t limit(){return 2ll<<30;}
int alloc(int64_t,int64_t,size_t,size_t,int,int64_t* off){*off=++calls;return 0;}
int map(void** p,size_t size,int,int,int64_t,size_t){if(fail==2) return -1;*p=calloc(1,size);++active;return *p?0:-1;}
int release(int64_t,size_t){return 0;}
int unmap(void* p,size_t){free(p);--active;return 0;}
int flex(void** p,size_t size,int,int,const char*){*p=calloc(1,size);++active;return 0;}
int freeFlex(void*,size_t){return 0;}
int queryCompute(SceVideodec2ComputeMemoryInfo* m){if(fail==1)return -1;m->cpu_gpu_size=0x4000;return 0;}
int queue(const SceVideodec2ComputeConfigInfo*,const SceVideodec2ComputeMemoryInfo*,void** q){if(fail==3)return -1;*q=(void*)1;++queues;return 0;}
int releaseQueue(void*){if(queueFails)return -1;--queues;return 0;}
int query(const SceVideodec2DecoderConfigInfo*,SceVideodec2DecoderMemoryInfo* m){if(fail==4)return -1;m->cpu_size=0x4000;m->gpu_size=0x4000;m->cpu_gpu_size=0x4000;m->max_frame_size=0x4000;m->frame_alignment=0x100;return 0;}
int create(const SceVideodec2DecoderConfigInfo*,const SceVideodec2DecoderMemoryInfo*,void** d){if(fail==5)return -1;*d=(void*)2;++decoders;return 0;}
int destroy(void*){if(deleteFails)return -1;--decoders;return 0;}
int reset(void*){return fail==6?-1:0;}
int decode(void*,SceVideodec2InputData*,SceVideodec2FrameBuffer* f,SceVideodec2OutputInfo* o){f->accepted=fail==8?0:1;o->valid=fail==8?0:1;o->picture_count=1;o->error=fail==9?1:0;o->codec=SCE_VIDEODEC2_CODEC_VP9;o->width=16;o->height=16;o->pitch=16;o->pitch_bytes=16;o->buffer=f->buffer;o->buffer_size=f->buffer_size;if(fail==7)o->buffer=(void*)1;return 0;}
int flush(void*,SceVideodec2FrameBuffer*,SceVideodec2OutputInfo*){return 0;}
DecoderApi functions(){DecoderApi a{};a.queryCompute=queryCompute;a.allocateQueue=queue;a.releaseQueue=releaseQueue;a.queryDecoder=query;a.createDecoder=create;a.deleteDecoder=destroy;a.reset=reset;a.decode=decode;a.flush=flush;a.directLimit=limit;a.allocateDirect=alloc;a.mapDirect=map;a.releaseDirect=release;a.unmap=unmap;a.mapFlexible=flex;a.releaseFlexible=freeFlex;return a;}
}
int main(){
    size_t size=0;assert(!alignSize(UINT64_MAX,SIZE_MAX,size));
    for(fail=1;fail<=6;++fail){DecoderSession s(functions(),log);assert(!s.open(16,16,false));assert(s.close());assert(active==0 && queues==0 && decoders==0);}
    fail=0;
    {DecoderSession s(functions(),log);assert(s.open(16,16,false));uint8_t packet[]={0x82};bool got=false;assert(s.submit(packet,1,0,got) && got);fail=8;assert(s.submit(packet,1,0,got) && !got);fail=7;assert(!s.submit(packet,1,1,got));deleteFails=true;int before=active;assert(!s.close());assert(active==before && queues==1 && decoders==1);deleteFails=false;assert(s.close());}
    assert(active==0 && queues==0 && decoders==0);
    fail=0;
    {DecoderSession s(functions(),log);assert(s.open(16,16,false));queueFails=true;int before=active;assert(!s.close());assert(active==before && queues==1 && decoders==0);queueFails=false;assert(s.close());}
    assert(active==0 && queues==0 && decoders==0);
    fail=0;
    {DecoderSession s(functions(),log,timer);assert(s.open(16,16,false));uint8_t packet[]={0x82};bool got=false;
     for(unsigned i=0;i<120;++i) assert(s.submit(packet,1,i,got) && got);
     assert(s.drain(got));const auto& m=s.results();assert(m.calls==120 && m.flushCalls==1 && m.pictures==120);
     assert(m.totalUs==1210000 && m.maxUs==10000 && m.over60==0 && m.over30==0);assert(s.close());}
    assert(active==0 && queues==0 && decoders==0);
    {DecoderSession s(functions(),log);assert(s.open(16,16,false));s.setConsumer(consume,nullptr);
     uint8_t packet[]={0x82};bool got=false;assert(s.submit(packet,1,0,got) && got && consumed==1);
     fail=7;assert(!s.submit(packet,1,1,got) && consumed==1);fail=0;s.setConsumer(reject,nullptr);
     assert(!s.submit(packet,1,2,got));assert(s.close());}
    assert(active==0 && queues==0 && decoders==0);
    for(unsigned depth=1;depth<=4;depth+=3){MediaSerializeVideoAudio=true;fail=0;DecoderSession s(functions(),log);assert(s.open(16,16,false,depth));fail=9;uint8_t packet[]={0x82};bool got=false;assert(!s.submit(packet,1,18,got));assert(pthread_mutex_trylock(&MediaVideoAudioMutex)==0);pthread_mutex_unlock(&MediaVideoAudioMutex);assert(s.close());assert(active==0 && queues==0 && decoders==0);}
    MediaSerializeVideoAudio=false;fail=0;{DecoderSession s(functions(),log);assert(!s.open(16,16,false,2));assert(active==0 && queues==0 && decoders==0);}
    puts("PASS: native allocation rollback, output bounds, teardown failure ownership and retry");
}
