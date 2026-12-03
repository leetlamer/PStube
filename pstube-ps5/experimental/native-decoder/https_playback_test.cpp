#define main httpsUnitMain
#define sceKernelUsleep mockNetworkSleep
#define timer networkTimer
#define log networkLog
#include "https_stream_test.cpp"
#undef log
#undef timer
#undef sceKernelUsleep
#undef main
#undef PSTUBE_HTTP_HOST
#define main mediaUnitMain
#include "media_test.cpp"
#undef main
#ifndef PSTUBE_PLAYBACK_ENTRY
#define PSTUBE_PLAYBACK_ENTRY main
#endif
int PSTUBE_PLAYBACK_ENTRY(int argc,char** argv){assert(argc==2 || argc==3 || argc==4);unsigned stage=argc>=3?static_cast<unsigned>(strtoul(argv[2],nullptr,10)):0;zipPath=argv[1];HttpStream stream(log,timer);configure(stream);if(argc<4 || strcmp(argv[3],"--no-stalls"))stream.enableStallTest();assert(stream.start("https://mock/fixture"));
 auto* bytes=static_cast<uint8_t*>(av_malloc(65536));auto* io=avio_alloc_context(bytes,65536,0,&stream,HttpStream::avRead,nullptr,HttpStream::avSeek);assert(io);io->seekable=0;
 DecoderApi a{};a.queryCompute=queryCompute;a.allocateQueue=queue;a.releaseQueue=freeQueue;a.queryDecoder=query;a.createDecoder=create;a.deleteDecoder=destroy;a.reset=reset;a.decode=decode;a.flush=flush;a.directLimit=limit;a.allocateDirect=alloc;a.mapDirect=map;a.releaseDirect=release;a.unmap=unmap;a.mapFlexible=flex;a.releaseFlexible=freeFlex;
 NativePresenter presenter;assert(playBuffered(a,presenter,log,timer,nullptr,io,stage));assert(stream.finish(false));assert(active==0);
 av_freep(&io->buffer);avio_context_free(&io);puts("PASS: complete incremental HTTPS demux/audio/video pipeline with two source stalls and mocked console outputs");return 0;
}
