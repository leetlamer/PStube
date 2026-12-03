#include "../../src/shared/core.h"
#include "third_party/sce_videodec2.h"
#include <curl/curl.h>
#include <algorithm>
#include <atomic>
#include <cassert>
#include <cstring>
#include <cstdio>
#include <time.h>
#include <fstream>
#include <iterator>
#include <pthread.h>
#include <unistd.h>
extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libswresample/swresample.h>
}
constexpr uint32_t PS5_PAD_BUTTON_CIRCLE=0x2000,PS5_PAD_BUTTON_OPTIONS=8;
int sceKernelUsleep(unsigned us){return usleep(us);}
namespace pstube_native {
using Log=void(*)(const char*,...);void quiet(const char*,...){}
struct DecoderApi{};
struct DirectVideoRangeCache{struct {void* address=nullptr;}memory;std::vector<uint8_t> bytes;DirectVideoRangeCache(DecoderApi&,Log){}bool open(size_t n){bytes.resize(n);memory.address=bytes.data();return true;}};
uint64_t testClock(){timespec t{};clock_gettime(CLOCK_MONOTONIC,&t);return uint64_t(t.tv_sec)*1000000+t.tv_nsec/1000;}
struct MediaPcm{std::atomic<uint64_t> first{0};MediaPcm()=default;MediaPcm(Log,uint64_t(*)()){}void configureSampleClock(bool){}bool configureCapacity(unsigned){return true;}bool open(){return true;}bool unhealthy(){return cancelled;}bool clockSnapshot(uint64_t& media){if(!first.load() || cancelled)return false;media=std::min(testClock()-first.load(),samples.load()*1000000/48000);return true;}bool finish(bool){cancel();return true;}std::atomic<uint64_t> samples{0};std::atomic<bool> cancelled{false};bool write(const int16_t*,unsigned count){samples+=count;return !cancelled;}bool start(){uint64_t zero=0;first.compare_exchange_strong(zero,testClock());return true;}void cancel(){cancelled=true;}};
struct YouTubeSelection{smarttube::Video metadata;std::string liveUrl,agent;};
inline std::string NativePlaybackError;
inline bool (*NativeReadMenu)(void*,uint32_t&)=nullptr;inline void* NativeReadMenuContext=nullptr;
inline int (*MediaControlPoll)(void*,MediaPcm&,Log,uint64_t)=nullptr;inline void* MediaControlContext=nullptr;
static std::string folder;static std::atomic<unsigned> requests{0};
bool ytFetch(const smarttube::Request& request,std::string& body,Log,std::atomic<bool>* cancel,size_t limit,curl_write_callback writer=nullptr,void* context=nullptr,long=25){assert(request.httpGet && request.authorization.empty());++requests;auto name=request.url.substr(request.url.find_last_of('/')+1);std::ifstream file(folder+"/"+name,std::ios::binary);if(!file)return false;std::string bytes((std::istreambuf_iterator<char>(file)),{});if(bytes.size()>limit)return false;for(size_t at=0;at<bytes.size();at+=997){if(cancel && cancel->load())return false;size_t n=std::min(size_t(997),bytes.size()-at);if(writer){if(writer(bytes.data()+at,1,n,context)!=n)return false;}else body.append(bytes.data()+at,n);}return true;}
}
#include "native_live_playback.h"
struct TestPresenter{unsigned frames=0;void resetMetrics(){}void configurePlayerUi(bool,int64_t,unsigned,unsigned,unsigned){}void setBetaDuration(int64_t){}void updateBetaVideo(const smarttube::Video&){}void setLiveVideo(bool){}void setPlayerTime(int64_t){}void setTarget(uint64_t){}bool frame(const SceVideodec2OutputInfo& picture){assert(picture.width==640 && picture.height==360);++frames;return true;}};
int main(int argc,char** argv){using namespace pstube_native;assert(argc==2);
 {NativeLivePlaylist compact;std::string header="#EXTM3U\n#EXT-X-TARGETDURATION:6\n#EXT-X-MEDIA-SEQUENCE:100\n";assert(NativeLivePlaylist::write(header.data(),1,header.size(),&compact)==header.size());for(unsigned i=0;i<2000;++i){std::string segment="#EXTINF:6,\nhttps://example.test/"+std::to_string(i)+std::string(200,'x')+".ts\n";for(char c:segment)assert(NativeLivePlaylist::write(&c,1,1,&compact)==1);}std::string result;assert(compact.finish(result) && result.size()<4096 && result.find("#EXT-X-MEDIA-SEQUENCE:2092")!=std::string::npos);smarttube::LiveHlsMediaInfo media;std::string error;assert(smarttube::validateLiveHlsMedia(result,"https://example.test/live.m3u8",error,&media) && media.segmentUrls.size()==8);puts("PASS: large DVR manifest compacted incrementally with corrected sequence");}
folder=argv[1];DecoderApi api;MediaPcm audio;NativeHlsInput input(api,quiet);NativeLiveDecoder decoder(api,input,audio,quiet);assert(input.start("https://example.test/live.m3u8","test") && decoder.start());uint64_t pictures=0;int64_t previous=-1;
 for(unsigned wait=0;wait<20000;){SceVideodec2OutputInfo frame{};int64_t stamp=0;if(decoder.front(frame,stamp)){assert(frame.width==640 && frame.height==360 && frame.buffer_size==640*360*3/2 && stamp>=previous);auto* bytes=static_cast<uint8_t*>(frame.buffer);assert(bytes[0]!=0xa5);previous=stamp;++pictures;decoder.pop();wait=0;}else{if(decoder.done.load())break;++wait;usleep(1000);}}
 assert(decoder.done.load() && !decoder.failed.load() && decoder.audioStarted.load() && pictures>=100 && audio.samples>100000);decoder.finish();input.finish();assert(requests>=3);printf("PASS: chunked HLS playlists/segments, AVC/AAC decoding, NV12 queue, monotonic PTS, audio (%llu frames) and cleanup (%llu pictures)\n",(unsigned long long)audio.samples.load(),(unsigned long long)pictures);
 {MediaPcm sink;NativeHlsInput source(api,quiet);NativeLiveDecoder stopping(api,source,sink,quiet);assert(source.start("https://example.test/live.m3u8","test") && stopping.start());usleep(100000);stopping.finish();source.finish();}
 {MediaPcm sink;NativeHlsInput video(api,quiet),sound(api,quiet);NativeLiveDecoder pictureWorker(api,video,sink,quiet,1),audioWorker(api,sound,sink,quiet,2);assert(video.start("https://example.test/video.m3u8","test") && sound.start("https://example.test/audio.m3u8","test") && pictureWorker.start() && audioWorker.start());unsigned shown=0;int64_t last=-1;
 for(unsigned wait=0;wait<20000;){SceVideodec2OutputInfo frame{};int64_t stamp=0;if(pictureWorker.front(frame,stamp)){assert(stamp>=last);last=stamp;++shown;pictureWorker.pop();wait=0;}else{if(pictureWorker.done.load() && audioWorker.done.load())break;++wait;usleep(1000);}}
 fprintf(stderr,"separate video_done=%d audio_done=%d video_failed=%d audio_failed=%d shown=%u audio_started=%d samples=%llu\n",pictureWorker.done.load(),audioWorker.done.load(),pictureWorker.failed.load(),audioWorker.failed.load(),shown,audioWorker.audioStarted.load(),(unsigned long long)sink.samples.load());assert(pictureWorker.done.load() && audioWorker.done.load() && !pictureWorker.failed.load() && !audioWorker.failed.load() && shown==180 && audioWorker.audioStarted.load() && sink.samples>100000);pictureWorker.finish();audioWorker.finish();video.finish();sound.finish();puts("PASS: independent video/audio HLS workers,180 pictures,AAC output and joined cancellation");}
 {std::ofstream master(folder+"/master.m3u8");master<<"#EXTM3U\n#EXT-X-MEDIA:TYPE=AUDIO,GROUP-ID=\"audio\",NAME=\"Original\",DEFAULT=YES,AUTOSELECT=YES,URI=\"audio.m3u8\"\n#EXT-X-STREAM-INF:BANDWIDTH=2000000,CODECS=\"avc1.64001f,mp4a.40.2\",RESOLUTION=640x360,FRAME-RATE=30,AUDIO=\"audio\"\nvideo.m3u8\n";master.close();YouTubeSelection source;source.liveUrl="https://example.test/master.m3u8";source.agent="host";TestPresenter presenter;uint64_t begin=testClock();MediaControlContext=&begin;MediaControlPoll=+[](void* p,MediaPcm&,Log,uint64_t){return testClock()-*static_cast<uint64_t*>(p)>1500000?1:0;};int action=0;assert((playNativeLive<TestPresenter,MediaPcm>(api,presenter,source,quiet,testClock,action)) && action==1 && presenter.frames>10);MediaControlPoll=nullptr;MediaControlContext=nullptr;puts("PASS: external-audio master selection, end-to-end audio-clock presentation and responsive stop");}
 puts("PASS: decoder/network cancellation while frame queue is backpressured");
}
