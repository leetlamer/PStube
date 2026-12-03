#define main mediaUnitMain
#include "media_test.cpp"
#undef main
std::atomic<bool> releaseSource{false};
void* produceAudio(void* p){auto& pcm=*static_cast<MediaPcm*>(p);int16_t block[2048]{};
 for(int i=0;i<20;++i)assert(pcm.write(block,1024));
 while(!releaseSource.load())usleep(500);
 for(int i=0;i<12;++i)assert(pcm.write(block,1024));assert(pcm.endInput());return nullptr;
}
int main(){MediaPcm pcm(log,timer);assert(pcm.open());pthread_t thread;assert(!pthread_create(&thread,nullptr,produceAudio,&pcm));
 assert(pcm.prebuffer(6,2000000));assert(pcm.start());while(!pcm.first())usleep(500);uint64_t original=pcm.first();
 usleep(750000);releaseSource=true;uint64_t target=0;assert(pcm.videoTarget(430000,target));
 assert(pcm.first()>original+250000);assert(timer()>=target);assert(!pthread_join(thread,nullptr));assert(pcm.finish(true));
 puts("PASS: audio starvation waits for refill and shifts video clock instead of catch-up");return 0;
}
