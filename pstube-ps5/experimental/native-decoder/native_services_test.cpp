#include "../../src/shared/core.h"
#include "../../src/shared/json.h"
#include "../../src/seek_preview.h"
#include "seek_cursor.h"
#include "native_avatar_frame.h"
#include "native_jpeg.h"
#include "native_preview_pixels.h"
#include <fstream>
#include <iterator>
#include <cassert>
#include <atomic>
#include <curl/curl.h>
#include <cstdarg>
#include <cstdio>
using Log=void (*)(const char*,...);
namespace pstube_native {
struct YouTubeSelection{std::string liveUrl;smarttube::Video metadata;int64_t durationUs=0;};
std::string NativeStoryboardSpec,NativeAccessToken;smarttube::Video NativeLastVideoInfo;
bool nativeCommunityMetrics(smarttube::Video&,Log,std::atomic<bool>* =nullptr){return true;}
struct DecoderApi{};
struct DirectVideoRangeCache{struct{void* address=nullptr;}memory;std::vector<uint32_t> pixels;DirectVideoRangeCache(DecoderApi&,Log){}bool open(size_t bytes){pixels.resize(bytes/4);memory.address=pixels.data();return true;}};
static std::string fixture;static unsigned downloads=0,sponsors=0;
void note(const char*,...){}
bool ytFetch(const smarttube::Request& request,std::string& body,Log,std::atomic<bool>*,size_t limit,curl_write_callback,void*,long timeout){assert(request.authorization.empty() && request.httpGet);if(request.url.find("i.ytimg.com/sb/")!=std::string::npos){assert(timeout==3 && limit==524288);++downloads;body=fixture;return true;}assert(request.url.find("https://sponsor.ajay.app/api/skipSegments?")==0);++sponsors;body=R"([{"category":"sponsor","actionType":"skip","videoDuration":120,"segment":[5,15]},{"category":"intro","actionType":"skip","videoDuration":120,"segment":[14,20]}])";return true;}
}
#include "native_service_prepare.h"
int main(int argc,char** argv){using namespace pstube_native;assert(argc==2);std::ifstream file(argv[1],std::ios::binary);fixture=std::string((std::istreambuf_iterator<char>(file)),{});assert(!fixture.empty());using namespace pstube_native;NativeAccessToken="not-sent-to-community-services";YouTubeSelection video;video.metadata.id="abcdefghijk";video.durationUs=120000000;NativeStoryboardSpec="https://i.ytimg.com/sb/fixture/storyboard3_L$L/$N.jpg|48#27#100#10#10#0#default#sig|160#90#60#3#3#2000#M$M#sig";NativeNextFetched=true;NativeCommunityMetrics=false;NativeSponsorEnabled=true;NativeSponsorCategories=5;
DecoderApi api;prepareNativeServices(api,video,note,0);assert(downloads==4 && sponsors==1 && NativePreparedStoryboard.width==160 && NativePreviewImages.size()==4 && NativeSponsorSegments.size()==1 && NativeSponsorMarkers.size()==2);
NativeStoryboardSpec.clear();prepareNativeServices(api,video,note,5000000);assert(downloads==4 && sponsors==1 && NativePreparedStoryboard.width==160);
 auto frame=NativePreparedStoryboard.at(0);auto& sheet=*NativePreviewImages.at(frame.url);std::vector<uint32_t> preview(480*270+2,0x12345678);assert(nativePreviewPixels(sheet,frame.crop,preview.data()+1,480*270));assert(preview.front()==0x12345678 && preview.back()==0x12345678);auto next=NativePreparedStoryboard.at(4);assert(nativePreviewPixels(sheet,next.crop,preview.data()+1,480*270));assert((preview[135*480+240+1]&255)>200 && ((preview[135*480+240+1]>>16)&255)<40);assert(!decodeNativeJpeg(fixture.data(),fixture.size(),nullptr,nullptr,0,{}, {},800,450,true));assert(!nativePreviewPixels(sheet,{sheet.width,0,160,90},preview.data()+1,480*270));assert(!nativePreviewPixels(sheet,frame.crop,preview.data()+1,480*270-1));int64_t target=-1;assert(!nativeSponsorAction(4000000,video.durationUs,target));assert(nativeSponsorAction(6000000,video.durationUs,target)==2 && target==20100000);assert(!nativeSponsorAction(6000000,video.durationUs,target));NativeSponsorLastEnd=-1;assert(nativeSponsorAction(7000000,video.durationUs,target)==2);NativeSponsorEnabled=false;assert(!nativeSponsorAction(7000000,video.durationUs,target));
assert(!nativeSeekIdleReady(2199999,1000000,0) && nativeSeekIdleReady(2200000,1000000,0) && !nativeSeekIdleReady(5000000,1000000,1) && !nativeSeekIdleReady(1,1000000,0));
std::vector<uint32_t> pixels(270*270+2,0x12345678);auto* base=pixels.data()+1;for(int i=0;i<192*192;++i)base[i]=unsigned(i);smarttube::Image image;image.width=image.height=192;image.externalPixels=base;image.externalCount=192*192;assert(!frameNativeAvatar(image,base,72900-1));assert(frameNativeAvatar(image,base,72900));for(int y=0;y<270;++y)for(int x=0;x<270;++x)assert(base[y*270+x]==(x>=39 && x<231 && y>=39 && y<231?unsigned((y-39)*192+x-39):0xff152331));assert(pixels.front()==0x12345678 && pixels.back()==0x12345678);
puts("PASS: pre-decoder preview caching, SponsorBlock fetch/filter/automatic skip/repeat guard, credential isolation, idle seek and padded avatar bounds");}
