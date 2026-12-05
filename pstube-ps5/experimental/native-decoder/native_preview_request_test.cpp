#include "../../src/shared/core.h"
#include <curl/curl.h>
#include <cassert>
#include <cstdarg>
#include <cstdio>
#include <thread>
#include <string>
using Log=void (*)(const char*,...);
struct Fake {curl_write_callback write=nullptr;void* context=nullptr;bool peer=false,host=false,ca=false,https=false;long timeout=0;};
static Fake state;static std::thread::id owner;static unsigned easyLive=0,multiLive=0,attached=0;static bool deliver=false;static CURLcode result=CURLE_OK;static std::string response;
extern "C" {
CURL* curl_easy_init(){assert(!easyLive++);owner=std::this_thread::get_id();state={};return reinterpret_cast<CURL*>(&state);}
void curl_easy_cleanup(CURL*){assert(owner==std::this_thread::get_id() && easyLive==1);--easyLive;}
CURLM* curl_multi_init(){assert(!multiLive++);return reinterpret_cast<CURLM*>(&multiLive);}
CURLMcode curl_multi_cleanup(CURLM*){assert(!attached && multiLive==1);--multiLive;return CURLM_OK;}
CURLMcode curl_multi_add_handle(CURLM*,CURL*){assert(!attached++);deliver=false;return CURLM_OK;}
CURLMcode curl_multi_remove_handle(CURLM*,CURL*){assert(attached==1);--attached;return CURLM_OK;}
CURLMcode curl_multi_perform(CURLM*,int* running){assert(owner==std::this_thread::get_id());if(!deliver && result==CURLE_OK && state.write)assert(state.write(response.data(),1,response.size(),state.context)==response.size());deliver=true;*running=0;return CURLM_OK;}
CURLMsg* curl_multi_info_read(CURLM*,int* remaining){static CURLMsg msg{};*remaining=0;if(!deliver)return nullptr;deliver=false;msg.msg=CURLMSG_DONE;msg.data.result=result;return &msg;}
CURLcode mockGetInfo(CURL*,int info,...){va_list args;va_start(args,info);auto* out=va_arg(args,long*);*out=info==CURLINFO_RESPONSE_CODE?(result==CURLE_OK?200:0):0;va_end(args);return CURLE_OK;}
CURLcode mockSetOpt(CURL*,int key,...){va_list args;va_start(args,key);switch(key){
case CURLOPT_WRITEFUNCTION:state.write=va_arg(args,curl_write_callback);break;case CURLOPT_WRITEDATA:state.context=va_arg(args,void*);break;
case CURLOPT_SSL_VERIFYPEER:state.peer=va_arg(args,long)==1;break;case CURLOPT_SSL_VERIFYHOST:state.host=va_arg(args,long)==2;break;
case CURLOPT_CAINFO:state.ca=std::string(va_arg(args,const char*))=="/app0/fixtures/pstube-ca.pem";break;case CURLOPT_PROTOCOLS_STR:state.https=std::string(va_arg(args,const char*))=="https";break;case CURLOPT_TIMEOUT:state.timeout=va_arg(args,long);break;default:break;}va_end(args);return CURLE_OK;}
}
void console_curl_setup(CURL*){}
CURLcode nativeTrust(CURL*){return CURLE_OK;}
namespace pstube_native {CURLcode nativeNetwork(CURL*){return CURLE_OK;}}
void trace(const char*,...){}
#undef curl_easy_setopt
#undef curl_easy_getinfo
#define curl_easy_setopt mockSetOpt
#define curl_easy_getinfo mockGetInfo
#include "native_preview_request.h"
int main(){using namespace pstube_native;NativePreviewRequest request(trace);smarttube::Request value;value.url="https://i.ytimg.com/sb/test/default.jpg";value.httpGet=true;value.accept="image/jpeg";
response="encoded image bytes";assert(request.start(value,false) && request.busy() && !request.ready());assert(state.peer && state.host && state.ca && state.https && state.timeout==4);request.pump();assert(request.ready() && request.ok && request.body==response && !easyLive && !multiLive);request.joinReady();assert(!request.ready());
response.assign(500000,'x');assert(request.start(value,false));request.pump();assert(request.ok && request.body.size()==500000);request.joinReady();
result=CURLE_SSL_CACERT_BADFILE;assert(request.start(value,false));request.pump();assert(request.ready() && !request.ok && request.body.empty());request.joinReady();
result=CURLE_OK;response=R"({"junk":[1,2],"storyboards":{"playerStoryboardSpecRenderer":{"spec":"fixture"}}})";assert(request.start(value,true));request.pump();assert(request.ok && request.body.find("fixture")!=std::string::npos && request.body.find("junk")==std::string::npos);
assert(request.start(value,false));request.finish();assert(!request.busy() && !request.ready() && !easyLive && !multiLive && !attached);
puts("PASS: UI-thread nonblocking preview completion, TLS configuration/failure, bounded metadata extraction, restart and cancellation cleanup");}
