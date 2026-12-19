#define PSTUBE_REGISTERED_TITLE
#include "../experimental/native-decoder/decoder_session.h"
#include <assert.h>
#include <stdlib.h>
#include <stdio.h>
using namespace pstube_native;
namespace {
int fail=0,active=0,queues=0,decoders=0,calls=0;bool deleteFails=false,queueFails=false;
void log(const char*,...) {}
int64_t limit(){return 2ll<<30;}
int alloc(int64_t,int64_t,size_t,size_t,int,int64_t* off){*off=++calls;return 0;}
int map(void** p,size_t size,int,int,int64_t,size_t){*p=calloc(1,size);++active;return *p?0:-1;}
int releaseErrors=0;
int release(int64_t,size_t){if(releaseErrors){--releaseErrors;return -1;}return 0;}
int unmap(void* p,size_t){free(p);--active;return 0;}
int flex(void** p,size_t size,int,int,const char*){*p=calloc(1,size);++active;return 0;}
int freeFlex(void*,size_t){return 0;}
int queryCompute(SceVideodec2ComputeMemoryInfo* m){m->cpu_gpu_size=0x4000;return 0;}
unsigned attempts=0,delayUs=0;
int queue(const SceVideodec2ComputeConfigInfo*,const SceVideodec2ComputeMemoryInfo*,void** q){
    ++attempts;
    if(fail==3)return -1;
    if(fail==4 || attempts<=3){
        if(fail==5){*q=(void*)1;++queues;}
        return int(0x811d0200u);
    }
    *q=(void*)1;++queues;return 0;}
int releaseQueue(void*){if(queueFails)return -1;--queues;return 0;}
int query(const SceVideodec2DecoderConfigInfo*,SceVideodec2DecoderMemoryInfo* m){if(fail==4)return -1;m->cpu_size=0x4000;m->gpu_size=0x4000;m->cpu_gpu_size=0x4000;m->max_frame_size=0x4000;m->frame_alignment=0x100;return 0;}
int create(const SceVideodec2DecoderConfigInfo*,const SceVideodec2DecoderMemoryInfo*,void** d){if(fail==5)return -1;*d=(void*)2;++decoders;return 0;}
int destroy(void*){if(deleteFails)return -1;--decoders;return 0;}
int reset(void*){return fail==6?-1:0;}
int decode(void*,SceVideodec2InputData*,SceVideodec2FrameBuffer* f,SceVideodec2OutputInfo* o){f->accepted=fail==8?0:1;o->valid=fail==8?0:1;o->picture_count=1;o->error=fail==9?1:0;o->codec=SCE_VIDEODEC2_CODEC_VP9;o->width=16;o->height=16;o->pitch=16;o->pitch_bytes=16;o->buffer=f->buffer;o->buffer_size=f->buffer_size;if(fail==7)o->buffer=(void*)1;return 0;}
int flush(void*,SceVideodec2FrameBuffer*,SceVideodec2OutputInfo*){return 0;}
DecoderApi functions(){DecoderApi a{};a.queryCompute=queryCompute;a.allocateQueue=queue;a.releaseQueue=releaseQueue;a.queryDecoder=query;a.createDecoder=create;a.deleteDecoder=destroy;a.reset=reset;a.decode=decode;a.flush=flush;a.directLimit=limit;a.allocateDirect=alloc;a.mapDirect=map;a.releaseDirect=release;a.unmap=unmap;a.mapFlexible=flex;a.releaseFlexible=freeFlex;return a;}
}

extern "C" int sceKernelUsleep(unsigned us){delayUs+=us;return 0;}
int main(){
    for(fail=0;fail<=5;++fail){
        delayUs=attempts=calls=0;
        releaseErrors=fail==2;
        DecoderSession session(functions(),log);
        session.allowQueueRebuild=fail!=1;
        assert(session.open(16,16,false)==(fail==0));
        unsigned expected=fail==3 || fail==5?1:fail==1 || fail==2?3:4;
        assert(attempts==expected);
        assert(delayUs==(expected==1?0u:expected==3?350000u:1100000u));
        if(fail)assert(calls==(fail==4?2:1));
        assert(session.close());
        assert(active==0 && queues==0 && decoders==0);
    }
}
