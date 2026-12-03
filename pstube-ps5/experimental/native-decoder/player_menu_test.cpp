#include "../../src/shared/core.h"
#include <atomic>
#include <cstring>
#include <unistd.h>
#include <stdint.h>
#include <stdio.h>
#include <assert.h>
#include <vector>
constexpr unsigned PS5_PAD_BUTTON_L1=0x400,PS5_PAD_BUTTON_R1=0x800,PS5_PAD_BUTTON_UP=0x10,PS5_PAD_BUTTON_DOWN=0x40,PS5_PAD_BUTTON_CROSS=0x4000,PS5_PAD_BUTTON_CIRCLE=0x2000,PS5_PAD_BUTTON_OPTIONS=8;
static uint64_t now=0;uint64_t timer(){return now;}int sceKernelUsleep(unsigned n){now+=n;return 0;}void note(const char*,...){}
namespace pstube_native {
using Log=void(*)(const char*,...);struct DecoderApi{};
static bool catalogReady=false;
struct NativePresenter{bool catalogMenu(const std::vector<smarttube::Video>&,unsigned,bool loading,bool,unsigned=0){catalogReady=!loading;return true;}unsigned draws=0,lastQuality=0;bool playerMenu(unsigned,unsigned quality,const char*,bool,int64_t=-1){lastQuality=quality;++draws;return true;}};
struct NativeControls{std::vector<uint32_t> input;size_t index=0;bool healthy=true;bool autoChoose=false;bool readMenu(uint32_t& buttons){if(autoChoose && !catalogReady)::usleep(500);if(autoChoose && catalogReady){buttons=0x4000;autoChoose=false;return true;}buttons=index<input.size()?input[index++]:0;return healthy;}};
static std::vector<unsigned> heights;static std::vector<int64_t> positions;static bool playbackOk=true;
bool loadTestVideoId(char* id,Log){snprintf(id,12,"aqz-KE-bpKQ");return true;}
bool probeRealYouTube(DecoderApi&,NativePresenter&,Log,uint64_t(*)(),bool baseline,unsigned height,int64_t pos,int64_t* resume=nullptr,const char* id=nullptr){assert(!baseline && id && strlen(id)==11);heights.push_back(height);positions.push_back(pos);if(resume && playbackOk)*resume=pos+5000000;return playbackOk;}
static std::atomic<int> fetchMode{0};static std::vector<std::string> queries;
bool validTestVideoId(const char* id){return id && strlen(id)==11;}
bool ytFetch(const smarttube::Request& request,std::string& body,Log,std::atomic<bool>* cancel,size_t responseLimit,size_t (*streamedWrite)(char*,size_t,size_t,void*),void* streamedContext){queries.push_back(request.body);assert(responseLimit==8u*1024*1024);if(fetchMode==2){while(!cancel->load())::usleep(500);return false;}if(fetchMode!=1)return false;body=R"({"contents":[{"videoRenderer":{"videoId":"abcdefghijk","title":{"simpleText":"Nature test"},"ownerText":{"simpleText":"Test channel"}}},{"videoRenderer":{"videoId":"abcdefghijk","title":{"simpleText":"Duplicate"}}},{"videoRenderer":{"videoId":"invalid","title":{"simpleText":"Rejected"}}}]})";body.append(2u*1024*1024,' ');if(streamedWrite){bool ok=streamedWrite(body.data(),1,body.size(),streamedContext)==body.size();body.clear();return ok;}return true;}

}
#include "player_menu.h"
#include "player_menu_view.h"
#include "native_catalog_view.h"
int main(int argc,char** argv){using namespace pstube_native;assert(argc==2);DecoderApi api;NativePresenter presenter;
NativeControls controls{{0,0x40,0,0x4000,0,0x40,0,0x4000,0,0x10,0,0x4000,0,0x2000}};assert(runPlayerMenu(api,presenter,controls,note,timer));assert(heights==std::vector<unsigned>({2160,1440}) && positions==std::vector<int64_t>({130000000,130000000}));
heights.clear();positions.clear();NativeControls beginning{{0,0x4000,0,0x2000}};assert(runPlayerMenu(api,presenter,beginning,note,timer));assert(positions[0]==0);
heights.clear();positions.clear();NativeControls resume{{0,0x4000,0,0x10,0,0x4000,0,0x2000}};assert(runPlayerMenu(api,presenter,resume,note,timer));assert(positions==std::vector<int64_t>({0,5000000}));
NativeControls unavailable{{0,0x10,0,0x4000,0,0x2000}};size_t calls=positions.size();assert(runPlayerMenu(api,presenter,unavailable,note,timer) && positions.size()==calls);
playbackOk=false;NativeControls failure{{0,0x4000,0,0x2000}};assert(!runPlayerMenu(api,presenter,failure,note,timer));playbackOk=true;
NativeControls disconnected;disconnected.healthy=false;assert(!runPlayerMenu(api,presenter,disconnected,note,timer));NativeControls idle;assert(runPlayerMenu(api,presenter,idle,note,timer));
{static unsigned replayCalls=0;CapturedReplayAction=+[](DecoderApi&,NativePresenter&,NativeControls&,Log,uint64_t(*)()){++replayCalls;return true;};NativeControls replay{{0,0x8000,0x8000,0x8000,0,0x2000}};assert(runPlayerMenu(api,presenter,replay,note,timer) && replayCalls==1);CapturedReplayAction=nullptr;}
std::vector<uint32_t> pixels(1920*1080+2,0x12345678);drawPlayerMenu(pixels.data()+1,3,2160,"aqz-KE-bpKQ",false,147000000);assert(pixels.front()==0x12345678 && pixels.back()==0x12345678);
fetchMode=0;NativeControls back{{0,0x40,0,0x40,0,0x40,0,0x4000,0,0x2000,0x2000,0,0x10,0,0x4000,0,0x2000}};assert(runPlayerMenu(api,presenter,back,note,timer) && presenter.lastQuality==1440);
fetchMode=1;{NativeCatalogJob job(note);assert(job.start());while(!job.done.load())::usleep(500);assert(job.success && job.videos.size()==1 && job.videos[0].id=="abcdefghijk");assert(job.finish());}
fetchMode=2;{NativeCatalogJob job(note);assert(job.start() && job.finish());assert(job.done.load() && !job.success);}
fetchMode=1;queries.clear();NativeControls tabs{{0,0x800,0x800,0,0x800,0x800,0,0x400,0x400,0,0x2000}};char selectedId[12]="aqz-KE-bpKQ";bool tabChanged=false;assert(pickNativeVideo(presenter,tabs,selectedId,tabChanged,note,timer) && !tabChanged);assert(queries.size()==4 && queries[0].find("nature")!=std::string::npos && queries[1].find("music")!=std::string::npos && queries[2].find("gaming")!=std::string::npos && queries[3].find("music")!=std::string::npos);
fetchMode=1;catalogReady=false;NativeControls choose;choose.autoChoose=true;char id[12]="aqz-KE-bpKQ";bool changed=false;assert(pickNativeVideo(presenter,choose,id,changed,note,timer));assert(changed && !strcmp(id,"abcdefghijk"));
FILE* f=fopen(argv[1],"wb");assert(f);fprintf(f,"P6\n1920 1080\n255\n");for(size_t i=1;i<pixels.size()-1;++i){unsigned char rgb[]={static_cast<unsigned char>(pixels[i]&255),static_cast<unsigned char>((pixels[i]>>8)&255),static_cast<unsigned char>((pixels[i]>>16)&255)};assert(fwrite(rgb,1,3,f)==3);}assert(!fclose(f));std::vector<smarttube::Video> preview;for(unsigned i=0;i<8;++i){smarttube::Video v;v.id="abcdefghijk";v.title="4K NATURE DOCUMENTARY TEST VIDEO";v.channel="EXAMPLE CHANNEL";preview.push_back(v);}drawNativeCatalog(pixels.data()+1,preview,2,false,false,2);assert(pixels.front()==0x12345678 && pixels.back()==0x12345678);std::string catalogPath=std::string(argv[1])+".catalog.ppm";f=fopen(catalogPath.c_str(),"wb");assert(f);fprintf(f,"P6\n1920 1080\n255\n");for(size_t i=1;i<pixels.size()-1;++i){unsigned char rgb[]={static_cast<unsigned char>(pixels[i]&255),static_cast<unsigned char>((pixels[i]>>8)&255),static_cast<unsigned char>((pixels[i]>>16)&255)};assert(fwrite(rgb,1,3,f)==3);}assert(!fclose(f));puts("PASS: catalogue fetch/parse/deduplication, cancel/join, selection and rendering bounds");puts("PASS: menu navigation, quality, repeated launch/return, beginning, failure, disconnect, idle and render bounds");}
