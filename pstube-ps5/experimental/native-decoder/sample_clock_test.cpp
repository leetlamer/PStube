#define main mediaUnitMain
#include "media_test.cpp"
#undef main
int main(){MediaPcm pcm(log,timer);pcm.configureSampleClock(true);assert(pcm.open());int16_t block[2048]{};for(int i=0;i<12;++i)assert(pcm.write(block,1024));assert(pcm.endInput());delayedAudioSubmissionUs=300000;uint64_t begin=timer();assert(pcm.start());uint64_t target=0;assert(pcm.videoTarget(130000,target));assert(timer()-begin>=300000);assert(pcm.finish(true));puts("PASS: video sample clock waits through delayed submission with queued PCM remaining");return 0;}
