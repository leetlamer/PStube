#define PSTUBE_NATIVE_BUFFERED
#define PSTUBE_NON_SEEK
#define main mediaUnitMain
#include "media_test.cpp"
#undef main
#include <curl/curl.h>
#undef curl_easy_setopt
#undef curl_easy_getinfo
CURLcode ytMockOption(CURL*,int,...);CURLcode ytMockInfo(CURL*,int,...);
#define curl_easy_setopt ytMockOption
#define curl_easy_getinfo ytMockInfo
#define PSTUBE_HTTP_HOST
void console_curl_setup(CURL*){}
#include "http_range_reader.h"
#include "youtube_source.h"
#undef curl_easy_setopt
#undef curl_easy_getinfo
using namespace pstube_native;
struct YtCurl{curl_write_callback body=nullptr,header=nullptr;curl_xferinfo_callback progress=nullptr;void* bodyArg=nullptr;void* headerArg=nullptr;void* progressArg=nullptr;std::string url,post,range;long status=0;bool peer=false,host=false,ca=false,https=false;};
static std::string videoFile,audioFile;static uint64_t videoBytes=0,audioBytes=0;static int fault=0;static unsigned playerCalls=0,encodingRequests=0;
extern "C" CURL* curl_easy_init(){return reinterpret_cast<CURL*>(new YtCurl);}
extern "C" void curl_easy_cleanup(CURL* c){delete reinterpret_cast<YtCurl*>(c);}
CURLcode ytMockOption(CURL* ptr,int option,...){auto& c=*reinterpret_cast<YtCurl*>(ptr);va_list a;va_start(a,option);switch(option){
 case CURLOPT_ACCEPT_ENCODING:if(va_arg(a,const char*))++encodingRequests;break;
 case CURLOPT_URL:c.url=va_arg(a,const char*);break;case CURLOPT_POSTFIELDS:c.post=va_arg(a,const char*);break;case CURLOPT_RANGE:c.range=va_arg(a,const char*);break;
 case CURLOPT_WRITEFUNCTION:c.body=va_arg(a,curl_write_callback);break;case CURLOPT_HEADERFUNCTION:c.header=va_arg(a,curl_write_callback);break;
 case CURLOPT_WRITEDATA:c.bodyArg=va_arg(a,void*);break;case CURLOPT_HEADERDATA:c.headerArg=va_arg(a,void*);break;
 case CURLOPT_XFERINFOFUNCTION:c.progress=va_arg(a,curl_xferinfo_callback);break;case CURLOPT_XFERINFODATA:c.progressArg=va_arg(a,void*);break;
 case CURLOPT_SSL_VERIFYPEER:c.peer=va_arg(a,long)==1;break;case CURLOPT_SSL_VERIFYHOST:c.host=va_arg(a,long)==2;break;case CURLOPT_CAINFO:c.ca=!strcmp(va_arg(a,const char*),"/app0/fixtures/pstube-ca.pem");break;
 case CURLOPT_PROTOCOLS_STR:c.https=!strcmp(va_arg(a,const char*),"https");break;default:break;}
 va_end(a);return CURLE_OK;}
CURLcode ytMockInfo(CURL* ptr,int info,...){auto& c=*reinterpret_cast<YtCurl*>(ptr);va_list a;va_start(a,info);*va_arg(a,long*)=info==CURLINFO_SSL_VERIFYRESULT?0:c.status;va_end(a);return CURLE_OK;}
extern "C" CURLcode curl_easy_perform(CURL* ptr){auto& c=*reinterpret_cast<YtCurl*>(ptr);assert(c.peer && c.host && c.ca && c.https);
 if(c.url.find("youtube.com")!=std::string::npos){c.status=200;std::string response;
  if(c.url.find("search")!=std::string::npos)response="{\"responseContext\":{\"visitorData\":\"TEST-VISITOR\"}}";
  else{++playerCalls;if((fault==10 && playerCalls<=4) || fault==12)response=R"({"responseContext":{"visitorData":"RETRY-VISITOR"},"playabilityStatus":{"status":"UNPLAYABLE","reason":"The page needs to be reloaded."}})";else if(fault==11)response=R"({"playabilityStatus":{"status":"UNPLAYABLE","reason":"Video removed"}})";else if(fault==1)response="{";else if(c.post.find("VISIONOS")==std::string::npos && fault!=9)response="{\"playabilityStatus\":{\"status\":\"SIGN_IN_REQUIRED\"}}";
   else{std::string cipher=fault==2?"&n=needs_transform":"";
    response="{\"playabilityStatus\":{\"status\":\"OK\"},\"streamingData\":{\"adaptiveFormats\":[{\"itag\":248,\"width\":1920,\"height\":1080,\"fps\":60,\"mimeType\":\"video/webm; codecs=vp9\",\"url\":\"https://r1.googlevideo.com/videoplayback?track=video"+cipher+"\",\"contentLength\":\""+std::to_string(videoBytes)+"\"},{\"itag\":251,\"bitrate\":64000,\"audioTrack\":{\"isAutoDubbed\":true},\"mimeType\":\"audio/webm; codecs=opus\",\"url\":\"https://r1.googlevideo.com/videoplayback?track=wrong-audio\",\"contentLength\":\"123456\"},{\"itag\":251,\"bitrate\":128000,\"mimeType\":\"audio/webm; codecs=opus\",\"url\":\"https://r1.googlevideo.com/videoplayback?track=audio"+cipher+"\",\"contentLength\":\""+std::to_string(audioBytes)+"\"}]}}";}}
  if(fault==4 || fault==5 || fault==6 || (fault==9 && c.post.find("VISIONOS")!=std::string::npos)){auto replace=[&](const char* from,const char* to){size_t at=response.find(from);if(at!=std::string::npos)response.replace(at,strlen(from),to);};replace("\"itag\":248",fault>=5?"\"itag\":315":"\"itag\":308");replace("\"width\":1920",fault>=5?"\"width\":3840":"\"width\":2560");replace("\"height\":1080",fault>=5?"\"height\":2160":"\"height\":1440");if(fault==5)replace("\"fps\":60","\"fps\":30");}
  return c.body(const_cast<char*>(response.data()),1,response.size(),c.bodyArg)==response.size()?CURLE_OK:CURLE_WRITE_ERROR;
 }
 if(fault==3)return CURLE_PEER_FAILED_VERIFICATION;
 if(MediaSerializeVideoAudio)assert(pthread_mutex_trylock(&MediaVideoAudioMutex)==EBUSY);
 bool audio=c.url.find("track=audio")!=std::string::npos;if((fault==7 && !audio) || fault==8)sceKernelUsleep(50000);const std::string& path=audio?audioFile:videoFile;uint64_t total=audio?audioBytes:videoBytes;unsigned long long first=0,last=0;assert(sscanf(c.range.c_str(),"%llu-%llu",&first,&last)==2 && last<total);c.status=206;
 char line[256];int n=snprintf(line,sizeof(line),"HTTP/1.1 206 Partial Content\r\n");if(c.header(line,1,n,c.headerArg)!=static_cast<size_t>(n))return CURLE_WRITE_ERROR;
 n=snprintf(line,sizeof(line),"Content-Range: bytes %llu-%llu/%llu\r\n",first,last,(unsigned long long)total);if(c.header(line,1,n,c.headerArg)!=static_cast<size_t>(n))return CURLE_WRITE_ERROR;
 n=snprintf(line,sizeof(line),"Content-Length: %llu\r\n",last-first+1);if(c.header(line,1,n,c.headerArg)!=static_cast<size_t>(n))return CURLE_WRITE_ERROR;
 FILE* f=fopen(path.c_str(),"rb");assert(f && !fseeko(f,first,SEEK_SET));uint64_t left=last-first+1;char bytes[16384];while(left){size_t count=left<sizeof(bytes)?static_cast<size_t>(left):sizeof(bytes);assert(fread(bytes,1,count,f)==count);if(c.body(bytes,1,count,c.bodyArg)!=count){fclose(f);return CURLE_WRITE_ERROR;}left-=count;}fclose(f);return CURLE_OK;
}
uint64_t fileBytes(const char* path){FILE* f=fopen(path,"rb");assert(f && !fseeko(f,0,SEEK_END));uint64_t n=ftello(f);fclose(f);return n;}
int visibleDecode(void* context,SceVideodec2InputData* input,SceVideodec2FrameBuffer* buffer,SceVideodec2OutputInfo* out){int rc=decode(context,input,buffer,out);if(out->valid)memset(out->buffer,96,static_cast<size_t>(out->pitch)*out->height);return rc;}
int visibleFlush(void* context,SceVideodec2FrameBuffer* buffer,SceVideodec2OutputInfo* out){int rc=flush(context,buffer,out);if(out->valid)memset(out->buffer,96,static_cast<size_t>(out->pitch)*out->height);return rc;}
static bool hostDelayedOutput=false,hostCacheOutput=false;static std::atomic<unsigned> hostPublishedPictures{0};
static thread_local uint8_t* delayedPicture=nullptr;static thread_local size_t delayedPictureBytes=0;
void publishCachePicture(const void* address,size_t bytes){if(!delayedPicture || address!=delayedPicture || bytes<delayedPictureBytes)return;memset(delayedPicture,96,delayedPictureBytes);delayedPicture=nullptr;HostCacheTransferObserver=nullptr;++hostPublishedPictures;}
void publishDelayedPicture(unsigned us){if(us<2000 || !delayedPicture)return;memset(delayedPicture,96,delayedPictureBytes);delayedPicture=nullptr;hostAfterSleep=nullptr;++hostPublishedPictures;}
static unsigned immediateHidden=0,immediateShown=0;static std::atomic<const void*> nativeOutputPointers[8]{};
void ownedPictureCheck(const SceVideodec2OutputInfo& out){for(auto& pointer:nativeOutputPointers)assert(out.buffer!=pointer.load());assert(out.buffer_size==uint64_t(out.pitch)*out.height*3/2);assert(static_cast<const uint8_t*>(out.buffer)[0]==96);}
int immediateDecode(void*,SceVideodec2InputData* input,SceVideodec2FrameBuffer* buffer,SceVideodec2OutputInfo* out){if(MediaSerializeVideoAudio)assert(pthread_mutex_trylock(&MediaVideoAudioMutex)==EBUSY);AccessUnit unit{static_cast<const uint8_t*>(input->au),static_cast<size_t>(input->au_size)};bool shown=false;assert(vp9Shown(unit,shown));if(shown)++immediateShown;else ++immediateHidden;picture(buffer,out);nativeOutputPointers[input->pts%8]=out->buffer;memset(out->buffer,96,static_cast<size_t>(out->pitch)*out->height);
 if(hostCacheOutput && shown){delayedPicture=static_cast<uint8_t*>(out->buffer);delayedPictureBytes=static_cast<size_t>(out->pitch)*out->height;memset(delayedPicture,32,delayedPictureBytes);HostCacheTransferObserver=publishCachePicture;}
 if(hostDelayedOutput && shown){delayedPicture=static_cast<uint8_t*>(out->buffer);delayedPictureBytes=static_cast<size_t>(out->pitch)*out->height;memset(delayedPicture,32,delayedPictureBytes);hostAfterSleep=publishDelayedPicture;}
 return 0;}
#ifdef PSTUBE_YOUTUBE_TEST_INCLUDED
#define main youtubeSourceTestMain
#endif
int main(int argc,char** argv){
 if(argc==2 && !strcmp(argv[1],"--retry")){videoBytes=audioBytes=100;YouTubeSelection source;fault=10;playerCalls=0;assert(resolveYouTube(source,log,"aqz-KE-bpKQ",1080) && playerCalls==7 && NativeTvVisitor=="RETRY-VISITOR");fault=11;playerCalls=0;assert(!resolveYouTube(source,log) && playerCalls==4);fault=12;playerCalls=0;assert(!resolveYouTube(source,log) && playerCalls==8);puts("PASS: explicit reload recovers once, visitor reused, permanent errors not retried, persistent reload bounded to two passes");return 0;}
 if(argc==2 && !strcmp(argv[1],"--profile-quality")){videoBytes=audioBytes=100;fault=9;YouTubeSelection selected;assert(resolveYouTube(selected,log,"aqz-KE-bpKQ",2160) && selected.height==2160);fault=0;assert(resolveYouTube(selected,log,"aqz-KE-bpKQ",2160) && selected.height==1080);puts("PASS: higher-quality later profile preferred; lower source remains valid fallback");return 0;}
 if(argc==2 && !strcmp(argv[1],"--resolution-caps")){videoBytes=audioBytes=100;YouTubeSelection selected;fault=4;assert(resolveYouTube(selected,log,"aqz-KE-bpKQ",1440) && selected.height==1440);fault=5;assert(!resolveYouTube(selected,log,"aqz-KE-bpKQ",1440));assert(resolveYouTube(selected,log,"aqz-KE-bpKQ",2160) && selected.height==2160 && selected.fps==30);fault=6;assert(resolveYouTube(selected,log,"aqz-KE-bpKQ",2160) && selected.height==2160 && selected.fps==60);unsigned before=playerCalls;assert(!resolveYouTube(selected,log,"aqz-KE-bpKQ",4320) && playerCalls==before);puts("PASS: explicit1440/2160 caps,4K30/60 and invalid cap rejection");return 0;}

 if(argc==2 && !strcmp(argv[1],"--validate-id")){
  assert(validTestVideoId("KcETuvOzgtw") && validTestVideoId("aqz-KE-bpKQ"));
  assert(!validTestVideoId(nullptr) && !validTestVideoId("short") && !validTestVideoId("abcdefghij/") && !validTestVideoId("abcdefghijk?"));
  YouTubeSelection invalid;assert(!resolveYouTube(invalid,log,"bad/id") && playerCalls==0);
  puts("PASS: test video IDs validated before network requests");return 0;
 }
 accurateHostAudioClock=argc==4 && (!strcmp(argv[3],"--decode-ahead") || !strcmp(argv[3],"--ahead-minute") || !strcmp(argv[3],"--wait-copy") || !strcmp(argv[3],"--cache-copy"));
 assert(argc==3 || argc==4);{std::string capped(1024u*1024,'x');char extra='y';assert(ytDocument(&extra,1,1,&capped)==0 && capped.size()==1024u*1024);}videoFile=argv[1];audioFile=argv[2];videoBytes=fileBytes(argv[1]);audioBytes=fileBytes(argv[2]);
 {smarttube::Json duplicate;std::string error;
 assert(smarttube::parseJson("{\"streamingData\":{\"adaptiveFormats\":[{\"itag\":251,\"url\":\"https://a\",\"contentLength\":\"100\"},{\"itag\":251,\"url\":\"https://b\",\"contentLength\":\"200\"}]}}",duplicate,error));
 assert(ytLength(duplicate,251,"https://a")==100 && ytLength(duplicate,251,"https://b")==200 && ytLength(duplicate,251,"https://missing")==0);
 duplicate.children[0].children[0].children[0].children[1].text="https://b";assert(ytLength(duplicate,251,"https://b")==0); // conflicting lengths for identical identity fail closed
 }
 if(argc==4 && (!strcmp(argv[3],"--moving") || !strcmp(argv[3],"--long") || !strcmp(argv[3],"--stream") || !strcmp(argv[3],"--slow-stream") || !strcmp(argv[3],"--dual-stream") || !strcmp(argv[3],"--dual-slow") || !strcmp(argv[3],"--dual-minute") || !strcmp(argv[3],"--dual-pause") || !strcmp(argv[3],"--dual-repeat") || !strcmp(argv[3],"--decode-ahead") || !strcmp(argv[3],"--ahead-minute") || !strcmp(argv[3],"--wait-copy") || !strcmp(argv[3],"--cache-copy"))){mockVideoWidth=640;mockVideoHeight=360;expectedPipelineDepth=1;YouTubeSelection moving;moving.videoUrl="https://r1.googlevideo.com/videoplayback?track=video";moving.videoBytes=videoBytes;moving.width=640;moving.height=360;moving.fps=30;moving.agent="test";
 DecoderApi a{};a.queryCompute=queryCompute;a.allocateQueue=queue;a.releaseQueue=freeQueue;a.queryDecoder=query;a.createDecoder=create;a.deleteDecoder=destroy;a.reset=reset;a.decode=immediateDecode;a.flush=flush;a.directLimit=limit;a.allocateDirect=alloc;a.mapDirect=map;a.releaseDirect=release;a.unmap=unmap;a.mapFlexible=flex;a.releaseFlexible=freeFlex;NativePresenter presenter;
 {HttpRangeReader queueReader(log,100);VideoPacketStream queueTest(a,log,queueReader,nullptr,nullptr,-1);assert(queueTest.open());uint8_t data[64]{};
 for(unsigned i=0;i<16;++i){data[0]=i;assert(queueTest.push(data,sizeof(data),i));}assert(!queueTest.push(data,1024*1024+1,0));
 for(unsigned i=0;i<5;++i){const uint8_t* value=nullptr;size_t size=0;int64_t pts=-1;assert(queueTest.front(value,size,pts) && size==64 && pts==i && value[0]==i);queueTest.pop();}
 for(unsigned i=16;i<21;++i){data[0]=i;assert(queueTest.push(data,sizeof(data),i));}
 struct Blocked{VideoPacketStream* queue;std::atomic<bool> entered{false};bool result=true;} blocked{&queueTest};pthread_t writer;
 assert(!pthread_create(&writer,nullptr,[](void* context)->void*{auto& b=*static_cast<Blocked*>(context);uint8_t bytes[64]{};b.entered=true;b.result=b.queue->push(bytes,sizeof(bytes),99);return nullptr;},&blocked));
 while(!blocked.entered)sceKernelUsleep(100);assert(queueTest.finish());pthread_join(writer,nullptr);assert(!blocked.result && queueTest.close() && active==0);}
 {HttpRangeReader integrityReader(log,100);VideoPacketStream checked(a,log,integrityReader,nullptr,nullptr,-1);assert(checked.open());uint8_t bytes[64]{};assert(checked.push(bytes,sizeof(bytes),1));const uint8_t* view=nullptr;size_t size=0;int64_t pts=0;assert(checked.front(view,size,pts));const_cast<uint8_t*>(view)[0]^=1;assert(!checked.front(view,size,pts));assert(!checked.finish() && checked.close() && active==0);}
 assert(probeMovingYouTubeVideo(a,presenter,moving,log,timer,0) && active==0 && pending==0);assert(immediateHidden>0 && immediateShown==150);
 moving.audioUrl="https://r1.googlevideo.com/videoplayback?track=audio";moving.audioBytes=audioBytes;
 assert(!probeMovingYouTubeVideo(a,presenter,moving,log,timer,0,true,5,true,true,0,false,true) && active==0 && pending==0);
 bool dual=!strcmp(argv[3],"--cache-copy") || !strcmp(argv[3],"--wait-copy") || !strcmp(argv[3],"--ahead-minute") || !strcmp(argv[3],"--decode-ahead") || !strcmp(argv[3],"--dual-repeat") || !strcmp(argv[3],"--dual-pause") || !strcmp(argv[3],"--dual-stream") || !strcmp(argv[3],"--dual-slow") || !strcmp(argv[3],"--dual-minute");
 bool streaming=dual || !strcmp(argv[3],"--stream") || !strcmp(argv[3],"--slow-stream");
 unsigned seconds=(!strcmp(argv[3],"--wait-copy") || !strcmp(argv[3],"--cache-copy"))?5:(!strcmp(argv[3],"--dual-minute") || !strcmp(argv[3],"--ahead-minute"))?60:strcmp(argv[3],"--moving")?15:5;
 if(!strcmp(argv[3],"--slow-stream"))fault=7;if(!strcmp(argv[3],"--dual-slow"))fault=8;
 bool cacheCopy=!strcmp(argv[3],"--cache-copy");
 bool aheadMinute=!strcmp(argv[3],"--ahead-minute") || !strcmp(argv[3],"--wait-copy") || cacheCopy;
 if(aheadMinute){hostDelayedOutput=!cacheCopy;hostCacheOutput=cacheCopy;for(auto& pointer:nativeOutputPointers)pointer=nullptr;HostPictureInspector=ownedPictureCheck;}
 assert(probeMovingYouTubeVideo(a,presenter,moving,log,timer,0,true,seconds,streaming,dual,aheadMinute?600u:!strcmp(argv[3],"--dual-pause")?90u:0u,aheadMinute,false,aheadMinute,aheadMinute && !cacheCopy?2000u:0u,cacheCopy) && active==0 && pending==0 && hostAudioOutputs>=235);assert(immediateShown==150+30*seconds);if(aheadMinute){assert(hostPublishedPictures==30*seconds);puts("PASS: delayed native mock pictures published before owned queue copy");}hostDelayedOutput=false;hostCacheOutput=false;HostPictureInspector=nullptr;fault=0;
 if(!strcmp(argv[3],"--decode-ahead")){for(auto& pointer:nativeOutputPointers)pointer=nullptr;HostPictureInspector=ownedPictureCheck;assert(probeMovingYouTubeVideo(a,presenter,moving,log,timer,0,true,15,true,true,0,true,true,true) && active==0 && pending==0 && audioInitializations==1);HostPictureInspector=nullptr;assert(immediateShown==1050);}
 if(!strcmp(argv[3],"--dual-repeat")){presenter.setParallelPresentation(false);assert(probeMovingYouTubeVideo(a,presenter,moving,log,timer,0,true,15,true,true) && active==0 && pending==0 && audioInitializations==1);assert(immediateShown==1050);presenter.setParallelPresentation(true);}


 a.decode=decode;if(!strcmp(argv[3],"--decode-ahead"))assert(!probeMovingYouTubeVideo(a,presenter,moving,log,timer,0,true,5,true,true,0,true,true) && active==0 && pending==0);
 a.decode=decode;if(!strcmp(argv[3],"--dual-stream") || !strcmp(argv[3],"--dual-slow"))assert(!probeMovingYouTubeVideo(a,presenter,moving,log,timer,0,true,5,true,true) && active==0 && pending==0);
 a.decode=decode;assert(!probeMovingYouTubeVideo(a,presenter,moving,log,timer,0) && active==0 && pending==0); // delayed depth1 output is rejected, not paired speculatively
 {YouTubeMotionSink sink(presenter,log,timer);SceVideodec2OutputInfo out{};assert(!YouTubeMotionSink::consume(&sink,out));sink.pending=true;sink.pts=-1;assert(!YouTubeMotionSink::consume(&sink,out));sink.shown=false;assert(YouTubeMotionSink::consume(&sink,out) && sink.displayed==0 && sink.hiddenOutputs==1);}

 uint8_t bad[]={0x92};AccessUnit unit{bad,1};bool shown=false;assert(!vp9Shown(unit,shown));puts("PASS: moving VP9 real altref/superframes, hidden-output suppression, 150PTS-paced frames and clean resources");return 0;}
 assert(validTestVideoId("KcETuvOzgtw") && validTestVideoId("aqz-KE-bpKQ"));
 assert(!validTestVideoId(nullptr) && !validTestVideoId("short") && !validTestVideoId("abcdefghij/") && !validTestVideoId("abcdefghijk?"));
 YouTubeSelection source;assert(resolveYouTube(source,log) && source.videoItag==248 && source.audioItag==251 && source.audioBytes==audioBytes && playerCalls==3);assert(probeYouTubeAudio(source,log));assert(probeYouTubeAudio(source,log,timer,true) && audioInitializations==1 && hostAudioOutputs>140);
 {uint64_t captureFrames=argc==4 && !strcmp(argv[3],"--capture-long")?720000:240000;std::vector<int16_t> captured(captureFrames*2+2,1234);YouTubePcmCapture capture{captured.data()+1,captureFrames,635184};assert(probeYouTubeAudio(source,log,timer,false,&capture));assert(captured.front()==1234 && captured.back()==1234);bool nonzero=false;for(size_t i=1;i+1<captured.size();++i)nonzero=nonzero || captured[i]!=0;assert(nonzero);}
 DecoderApi a{};a.queryCompute=queryCompute;a.allocateQueue=queue;a.releaseQueue=freeQueue;a.queryDecoder=query;a.createDecoder=create;a.deleteDecoder=destroy;a.reset=reset;a.decode=visibleDecode;a.flush=visibleFlush;a.directLimit=limit;a.allocateDirect=alloc;a.mapDirect=map;a.releaseDirect=release;a.unmap=unmap;a.mapFlexible=flex;a.releaseFlexible=freeFlex;NativePresenter presenter;
 assert(probeYouTubeVideo(a,presenter,source,log,timer) && active==0 && pending==0);
 a.decode=decode;a.flush=flush;assert(!probeYouTubeVideo(a,presenter,source,log,timer) && active==0); // black mock output must not pass visibility
 fault=4;YouTubeSelection high;assert(resolveYouTube(high,log) && high.videoItag==308 && high.width==2560 && high.height==1440 && high.fps==60);fault=5;YouTubeSelection ultra;assert(!resolveYouTube(ultra,log));fault=6;YouTubeSelection tooFast;assert(!resolveYouTube(tooFast,log));fault=0;
 fault=1;YouTubeSelection rejected;assert(!resolveYouTube(rejected,log));fault=2;assert(!resolveYouTube(rejected,log));fault=3;assert(!probeYouTubeAudio(source,log));assert(active==0);
 {HttpRangeReader reader(log,100);assert(!reader.openHttps("https://evilgooglevideo.com/videoplayback","/app0/fixtures/pstube-ca.pem","test"));assert(!reader.openHttps("https://user@r1.googlevideo.com/videoplayback","/app0/fixtures/pstube-ca.pem","test"));}
 puts("PASS: existing resolver profile fallback, malformed/signature rejection, HTTPS restrictions/TLS failure, real Opus decode and native-mock first keyframe");
 return 0;
}
