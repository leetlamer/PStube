#define main mediaUnitMain
#include "media_test.cpp"
#undef main
int main(){MediaPcm pcm(log,timer);assert(pcm.open());int16_t block[2048]{};for(int i=0;i<6;++i)assert(pcm.write(block,1024));assert(pcm.endInput());corruptAudioGuard=true;assert(pcm.start());assert(!pcm.finish(true));assert(hostAudioOutputs==1);puts("PASS: simulated native output overrun is detected and fails playback");return 0;}
