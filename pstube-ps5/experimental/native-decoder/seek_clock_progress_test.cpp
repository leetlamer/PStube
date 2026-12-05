#define main mediaUnitMain
#include "media_test.cpp"
#undef main
#include <thread>
int main(){MediaPcm pcm(log,timer);pcm.configureSampleClock(true);assert(pcm.open());int16_t block[2048]{};for(int i=0;i<12;++i)assert(pcm.write(block,1024));assert(pcm.start());bool fed=false;
std::thread producer([&]{fed=true;for(int i=0;i<520;++i)if(!pcm.write(block,1024)){fed=false;break;}pcm.endInput();});
uint64_t target=0,begin=timer();assert(pcm.videoTarget(10500000,target));assert(timer()-begin>10000000);producer.join();assert(fed && pcm.finish(true));puts("PASS: seek timestamp gap exceeding ten seconds survives while audio keeps progressing");}
