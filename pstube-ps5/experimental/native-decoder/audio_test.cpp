#include <stdint.h>
#include <stddef.h>
#include <assert.h>
#include <atomic>
#include <stdio.h>
#include <unistd.h>
namespace pstube_native {using Log=void(*)(const char*,...);}
constexpr int PS5_USER_ID_SYSTEM=255;
int sceAudioOutInit();int sceAudioOutOpen(int,int,int,unsigned,unsigned,unsigned);
int sceAudioOutOutput(int,const void*);int sceAudioOutClose(int);
extern "C" int sceKernelUsleep(unsigned);
#include "native_audio.h"
using namespace pstube_native;
namespace {int initCount=0,ports=0,outputs=0,failAfter=0;std::atomic<uint64_t> ticks{1000000};
uint64_t timer(){return ticks.fetch_add(1000);}
void log(const char*,...){} }
int sceAudioOutInit(){++initCount;return 0;}
int sceAudioOutOpen(int user,int,int,unsigned block,unsigned rate,unsigned format){assert(user==255 && block==1024 && rate==48000 && format==1);++ports;outputs=0;return 1;}
int sceAudioOutOutput(int,const void* p){if(p){++outputs;if(failAfter && outputs>=failAfter)return -1;}return 0;}
int sceAudioOutClose(int){--ports;return 0;}
extern "C" int sceKernelUsleep(unsigned us){return usleep(us);}
int main(){
 assert(syncToneSample(0)==1500 && syncToneSample(48)==-1500 && syncToneSample(3840)==0);
 assert(syncToneSample(48000)==1500 && syncToneSample(96000)==0);
 assert(syncFlashFrame(0) && !syncFlashFrame(5) && syncFlashFrame(60) && !syncFlashFrame(120));
 {NativeAudio audio(log,timer);for(int i=0;i<3;++i){assert(audio.start());assert(audio.finish());assert(outputs==94 && ports==0);}assert(initCount==1);}
 failAfter=5;{NativeAudio audio(log,timer);audio.start();assert(!audio.finish());assert(ports==0);}
 puts("PASS: stereo audio blocks, repeated port lifetime, init once, output failure and sync markers");
}
