#define PSTUBE_YOUTUBE_TEST_INCLUDED
#include "youtube_source_test.cpp"
#undef main
int main(int argc,char** argv){
    assert(argc==2);audioFile=argv[1];audioBytes=fileBytes(argv[1]);
    YouTubeSelection source;source.audioUrl="https://r1.googlevideo.com/videoplayback?track=audio";source.audioBytes=audioBytes;source.agent="test";
    MediaPcm pcm(log,timer);assert(pcm.configureCapacity(8) && pcm.open());
    YouTubePcmCapture capture;capture.sink=&pcm;capture.startFrame=335ull*48000;capture.frames=5ull*48000;
    struct Feed {YouTubeSelection* source;YouTubePcmCapture* capture;MediaPcm* pcm;bool ok=false;} feed{&source,&capture,&pcm};
    pthread_t producer{};assert(!pthread_create(&producer,nullptr,+[](void* p)->void*{auto& f=*static_cast<Feed*>(p);f.ok=probeYouTubeAudio(*f.source,log,timer,false,f.capture);if(f.ok)f.ok=f.pcm->endInput();else f.pcm->cancel();return nullptr;},&feed));
    assert(pcm.prebuffer(8,30000000) && pcm.start());pthread_join(producer,nullptr);
    assert(feed.ok && pcm.finish(true));assert(hostAudioOutputs>0);
    puts("PASS: streaming audio seek beyond old327second packet limit, exact five-second target and clean PCM teardown");
}
