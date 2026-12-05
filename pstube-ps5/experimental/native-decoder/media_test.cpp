#include "decoder_session.h"
#include <assert.h>
#include <stdio.h>
#include <stdarg.h>
#include <string.h>
#include <stdlib.h>
#include <errno.h>
#include <time.h>
#include <unistd.h>
#include <pthread.h>
constexpr int PS5_USER_ID_SYSTEM=255;
int audioInitializations=0;
int sceAudioOutInit(){return ++audioInitializations==1?0:-1;}
bool accurateHostAudioClock=false;uint64_t hostAudioDeadline=0;uint64_t timer();
int sceAudioOutOpen(int,int,int,unsigned,unsigned,unsigned){hostAudioDeadline=0;return 1;}
bool corruptAudioGuard=false;unsigned hostAudioOutputs=0;std::atomic<unsigned> hostNativeAudioActive{0};unsigned delayedAudioSubmissionUs=0;
int sceAudioOutOutput(int,const void* p){if(p){++hostNativeAudioActive;++hostAudioOutputs;if(hostAudioOutputs==5 && delayedAudioSubmissionUs)usleep(delayedAudioSubmissionUs);if(corruptAudioGuard){reinterpret_cast<uint64_t*>(const_cast<void*>(p))[512]^=1;corruptAudioGuard=false;}if(accurateHostAudioClock){uint64_t now=timer();if(!hostAudioDeadline || now>hostAudioDeadline+42666)hostAudioDeadline=now;hostAudioDeadline+=21333;while(timer()<hostAudioDeadline)usleep(100);}else usleep(21333);--hostNativeAudioActive;}return 0;}
int sceAudioOutClose(int){return 0;}
thread_local void (*hostAfterSleep)(unsigned)=nullptr;
int sceKernelUsleep(unsigned us){int rc=usleep(us);if(!rc && hostAfterSleep)hostAfterSleep(us);return rc;}
uint64_t timer(){timespec t{};clock_gettime(CLOCK_MONOTONIC,&t);return uint64_t(t.tv_sec)*1000000+t.tv_nsec/1000;}
namespace pstube_native {
inline void (*HostPictureInspector)(const SceVideodec2OutputInfo&)=nullptr;
class NativePresenter {
    uint64_t target=0;unsigned frames=0,cancelAfter=0;
public:
    void setFilteredScaling(bool){}
    void setMotionReference(bool,bool){}
    void setPrepareBeforeDeadline(bool){}
    void setParallelPresentation(bool){}
    static bool consume(void* context,const SceVideodec2OutputInfo& out){return static_cast<NativePresenter*>(context)->frame(out);}
    void cancelAt(unsigned n){cancelAfter=n;}
    void resetMetrics(){frames=0;}
    void setTarget(uint64_t t){target=t;}
    bool frame(const SceVideodec2OutputInfo& out){if(HostPictureInspector)HostPictureInspector(out);while(timer()<target)usleep(500);++frames;return !cancelAfter || frames<cancelAfter;}
    void report(unsigned,unsigned){printf("host_frames=%u\n",frames);}
};
}
#include "compressed_media.h"
#ifdef PSTUBE_NATIVE_BUFFERED
#include "buffered_media.h"
#ifdef PSTUBE_HTTP_HOST
#include "http_media.h"
#endif
#endif
using namespace pstube_native;
namespace {
unsigned mockVideoWidth=1920,mockVideoHeight=1080;unsigned expectedPipelineDepth=4;int active=0;void log(const char* f,...){va_list a;va_start(a,f);vprintf(f,a);puts("");va_end(a);}
int64_t limit(){return 2ll<<30;}
int alloc(int64_t,int64_t,size_t,size_t,int,int64_t* off){*off=0;return 0;}
int map(void** p,size_t n,int,int,int64_t,size_t){*p=calloc(1,n);if(*p)++active;return *p?0:-1;}
int unmap(void* p,size_t){free(p);--active;return 0;}
int release(int64_t,size_t){return 0;}
int flex(void** p,size_t n,int,int,const char*){*p=calloc(1,n);if(*p)++active;return *p?0:-1;}
int freeFlex(void*,size_t){return 0;}
int queryCompute(SceVideodec2ComputeMemoryInfo* m){m->cpu_gpu_size=16384;return 0;}
int queue(const SceVideodec2ComputeConfigInfo*,const SceVideodec2ComputeMemoryInfo*,void** q){*q=(void*)1;return 0;}
int freeQueue(void*){return 0;}
int query(const SceVideodec2DecoderConfigInfo* config,SceVideodec2DecoderMemoryInfo* m){assert(config->pipeline_depth==expectedPipelineDepth);m->max_frame_size=mockVideoWidth*mockVideoHeight*3/2;m->frame_alignment=256;return 0;}
int create(const SceVideodec2DecoderConfigInfo*,const SceVideodec2DecoderMemoryInfo*,void** d){*d=(void*)1;return 0;}
int pending=0;
int destroy(void*){pending=0;return 0;}
int reset(void*){return 0;}
void picture(SceVideodec2FrameBuffer* f,SceVideodec2OutputInfo* o){f->accepted=1;o->valid=o->picture_count=1;o->codec=SCE_VIDEODEC2_CODEC_VP9;o->width=mockVideoWidth;o->height=mockVideoHeight;o->pitch=o->pitch_bytes=mockVideoWidth;o->buffer=f->buffer;o->buffer_size=f->buffer_size;}
int decode(void*,SceVideodec2InputData*,SceVideodec2FrameBuffer* f,SceVideodec2OutputInfo* o){if(MediaSerializeVideoAudio){assert(hostNativeAudioActive.load()==0);usleep(1000);}if(++pending>3){--pending;picture(f,o);}return 0;}
int flush(void*,SceVideodec2FrameBuffer* f,SceVideodec2OutputInfo* o){if(pending){--pending;picture(f,o);}return 0;}

}
int64_t nonseek(void* p,int64_t n,int whence){return whence==AVSEEK_SIZE?mediaSeek(p,n,whence):AVERROR(ENOSYS);}
unsigned hostReadStalls=0;uint64_t hostNextStall=6u*1024*1024;bool hostStallSource=false;
int hostFixtureRead(void* opaque,uint8_t* bytes,int count){
    if(hostStallSource && hostReadStalls<2 && static_cast<uint64_t>(ftello(static_cast<FILE*>(opaque)))>=hostNextStall){++hostReadStalls;hostNextStall+=8u*1024*1024;usleep(2200000);}
    return mediaRead(opaque,bytes,count);
}
int main(int argc,char** argv){assert(pstube_native::nativeWorkerAttributes.prepare());hostStallSource=argc==3 && !strcmp(argv[2],"--2160-stalls");hostReadStalls=0;hostNextStall=6u*1024*1024;assert(argc==2 || argc==3);bool higher=argc==3 && !strcmp(argv[2],"--1440");bool ultra=argc==3 && (!strcmp(argv[2],"--2160-interactive") || !strcmp(argv[2],"--2160-pause") || !strcmp(argv[2],"--2160-long") || !strcmp(argv[2],"--2160") || !strcmp(argv[2],"--2160-depth1") || !strcmp(argv[2],"--2160-silent") || !strcmp(argv[2],"--2160-cancel") || !strcmp(argv[2],"--2160-stalls") || !strcmp(argv[2],"--2160-gated") || (!strcmp(argv[2],"--2160-long") || !strcmp(argv[2],"--2160-pause") || !strcmp(argv[2],"--2160-interactive") || !strcmp(argv[2],"--2160-lean") || !strcmp(argv[2],"--2160-stalls") || !strcmp(argv[2],"--2160-cancel")));if(argc==3 && !strcmp(argv[2],"--2160-depth1"))expectedPipelineDepth=1;if(higher){mockVideoWidth=2560;mockVideoHeight=1440;}if(ultra){mockVideoWidth=3840;mockVideoHeight=2160;}DecoderApi a{};a.queryCompute=queryCompute;a.allocateQueue=queue;a.releaseQueue=freeQueue;a.queryDecoder=query;a.createDecoder=create;a.deleteDecoder=destroy;a.reset=reset;a.decode=decode;a.flush=flush;a.directLimit=limit;a.allocateDirect=alloc;a.mapDirect=map;a.releaseDirect=release;a.unmap=unmap;a.mapFlexible=flex;a.releaseFlexible=freeFlex;NativePresenter presenter;bool cancel=argc==3 && !strcmp(argv[2],"--cancel");if(cancel)presenter.cancelAt(20);
#ifdef PSTUBE_HTTP_HOST
 bool ok=playHttp(a,presenter,log,timer,argv[1]);
#elif defined(PSTUBE_NON_SEEK)
 FILE* f=fopen(argv[1],"rb");assert(f);auto* bytes=static_cast<uint8_t*>(av_malloc(65536));auto* io=avio_alloc_context(bytes,65536,0,f,hostFixtureRead,nullptr,nonseek);assert(io);io->seekable=0;
 bool ok=playBuffered(a,presenter,log,timer,argv[1],io,(higher||ultra)?9:0,mockVideoWidth,mockVideoHeight,expectedPipelineDepth,argc==3 && !strcmp(argv[2],"--2160-gated"),argc==3 && !strcmp(argv[2],"--2160-silent"),argc==3 && (!strcmp(argv[2],"--2160-long") || !strcmp(argv[2],"--2160-pause") || !strcmp(argv[2],"--2160-interactive") || !strcmp(argv[2],"--2160-lean") || !strcmp(argv[2],"--2160-stalls") || !strcmp(argv[2],"--2160-cancel")),argc==3 && (!strcmp(argv[2],"--2160-long") || !strcmp(argv[2],"--2160-pause") || !strcmp(argv[2],"--2160-interactive") || !strcmp(argv[2],"--2160-lean") || !strcmp(argv[2],"--2160-stalls") || !strcmp(argv[2],"--2160-cancel")),argc==3 && !strcmp(argv[2],"--2160-cancel")?180:0,argc==3 && !strcmp(argv[2],"--2160-long")?3600:720,argc==3 && !strcmp(argv[2],"--2160-pause")?180:0);av_freep(&io->buffer);avio_context_free(&io);fclose(f);
#elif defined(PSTUBE_NATIVE_BUFFERED)
 bool ok=playBuffered(a,presenter,log,timer,argv[1]);
#else
 bool ok=playCompressed(a,presenter,log,timer,argv[1]);
#endif
 assert((cancel?!ok:ok) && active==0);puts("PASS: actual WebM demux/Opus decode with mocked native video/audio sinks and bounded queue");return 0;}
