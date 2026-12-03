#define PSTUBE_YOUTUBE_TEST_INCLUDED
#include "youtube_source_test.cpp"
#undef main
#include "captured_replay.h"
static unsigned waitingVisible=0;
int replayDelete(void* p){waitingVisible=0;return destroy(p);}
int replayDecode(void*,SceVideodec2InputData* in,SceVideodec2FrameBuffer* fb,SceVideodec2OutputInfo* out){AccessUnit unit{static_cast<const uint8_t*>(in->au),static_cast<size_t>(in->au_size)};bool shown=false;assert(vp9Shown(unit,shown));picture(fb,out);if(shown)++waitingVisible;if(shown && waitingVisible>3){--waitingVisible;memset(out->buffer,96,static_cast<size_t>(out->pitch)*out->height*3/2);}return 0;}
int replayFlush(void*,SceVideodec2FrameBuffer* fb,SceVideodec2OutputInfo* out){if(waitingVisible){--waitingVisible;picture(fb,out);memset(out->buffer,96,static_cast<size_t>(out->pitch)*out->height*3/2);}return 0;}
int main(int argc,char** argv){assert(argc==2);assert(nativePipelineForHeight(1080)==4 && nativePipelineForHeight(1440)==4 && nativePipelineForHeight(2160)==1);mockVideoWidth=640;mockVideoHeight=360;DecoderApi a{};a.queryCompute=queryCompute;a.allocateQueue=queue;a.releaseQueue=freeQueue;a.queryDecoder=query;a.createDecoder=create;a.deleteDecoder=replayDelete;a.reset=reset;a.decode=replayDecode;a.flush=replayFlush;a.directLimit=limit;a.allocateDirect=alloc;a.mapDirect=map;a.releaseDirect=release;a.unmap=unmap;a.mapFlexible=flex;a.releaseFlexible=freeFlex;NativePresenter presenter;
for(unsigned depth:{4u,1u}){expectedPipelineDepth=depth;bool cancelled=false;assert(replayCapturedCase(a,presenter,log,timer,argv[1],2,depth,30,nullptr,nullptr,cancelled));assert(!cancelled && active==0 && waitingVisible==0);}
expectedPipelineDepth=4;bool cancelled=false;assert(replayCapturedCase(a,presenter,log,timer,argv[1],4,4,30,+[](void*){return true;},nullptr,cancelled));assert(cancelled && active==0 && waitingVisible==0);assert(!replayCapturedCase(a,presenter,log,timer,"/tmp/pstube-no-such-capture.ivf",4,4,30,nullptr,nullptr,cancelled));assert(active==0);puts("PASS: same local IVF replay at pipelines4/1, no HTTP/audio, delayed frames, cancellation, missing-file rejection and cleanup");}
