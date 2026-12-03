#define PSTUBE_NATIVE_BUFFERED
#define PSTUBE_NON_SEEK
#define main mediaUnitMain
#include "media_test.cpp"
#undef main
int main(int argc,char** argv){assert(argc==3);mockVideoWidth=3840;mockVideoHeight=2160;
 DecoderApi a{};a.queryCompute=queryCompute;a.allocateQueue=queue;a.releaseQueue=freeQueue;a.queryDecoder=query;a.createDecoder=create;a.deleteDecoder=destroy;a.reset=reset;a.decode=decode;a.flush=flush;a.directLimit=limit;a.allocateDirect=alloc;a.mapDirect=map;a.releaseDirect=release;a.unmap=unmap;a.mapFlexible=flex;a.releaseFlexible=freeFlex;
 const int64_t targets[]={30000000ll,10000000ll};for(int64_t target:targets){FILE* f=fopen(argv[1],"rb");assert(f);auto* bytes=static_cast<uint8_t*>(av_malloc(65536));auto* io=avio_alloc_context(bytes,65536,0,f,mediaRead,nullptr,mediaSeek);assert(io);io->seekable=AVIO_SEEKABLE_NORMAL;NativePresenter p;
  assert(playBuffered(a,p,log,timer,nullptr,io,9,3840,2160,4,false,false,true,true,180,720,0,nullptr,target));av_freep(&io->buffer);avio_context_free(&io);fclose(f);assert(active==0 && pending==0);}
 char name[]="seek-recovery",mode[]="--1440";char* args[]={name,argv[2],mode};assert(mediaUnitMain(3,args)==0 && active==0 && pending==0);assert(audioInitializations==1);
 puts("PASS: keyframe seeks30s/10s, preroll discard/audio trim, bounded cancel and1440recovery");
}
