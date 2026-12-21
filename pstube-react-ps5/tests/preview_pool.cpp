#include "../src/shared/core.h"
#include <cassert>
#include <curl/curl.h>
#include <cstdio>

// Use real curl handles and simulate only completion. No external requests.
namespace pstube_native {
using Log=void(*)(const char*,...);
static void quiet(const char*,...){}
static void console_curl_setup(CURL*){}
static CURLcode nativeAccountFullTrust(CURL*){return CURLE_OK;}
static CURLcode nativeNetwork(CURL*){return CURLE_OK;}
static int pools=0,closed=0;
static bool pending=false;
static long status=200;
static CURLM* createPool(){++pools;return curl_multi_init();}
static CURLMcode closePool(CURLM* multi){++closed;return curl_multi_cleanup(multi);}
static CURLMcode complete(CURLM*,int* running){*running=0;pending=true;return CURLM_OK;}
static CURLMsg* readCompletion(CURLM*,int* remaining){
    if(!pending)return nullptr;
    pending=false;
    *remaining=0;
    static CURLMsg message{};
    message.msg=CURLMSG_DONE;
    message.data.result=CURLE_OK;
    return &message;
}
static CURLcode info(CURL*,CURLINFO key,long* value){
    *value=key==CURLINFO_RESPONSE_CODE?status:0;
    return CURLE_OK;
}
}
#define curl_multi_init createPool
#define curl_multi_cleanup closePool
#define curl_multi_perform complete
#define curl_multi_info_read readCompletion
#undef curl_easy_getinfo
#define curl_easy_getinfo info
#include "../experimental/native-decoder/native_preview_request.h"

int main(){
    using namespace pstube_native;
    assert(curl_global_init(CURL_GLOBAL_DEFAULT)==CURLE_OK);
    smarttube::Request get;
    get.url="https://example.org/1.jpg";
    get.httpGet=true;
    get.accept="image/jpeg";
    {
        NativePreviewRequest request(quiet);
        for(int i=0;i<3;++i){
            assert(request.start(get,false) && request.busy() && request.body.empty());
            request.body="sheet";
            request.pump();
            assert(request.ok && request.ready() && !request.busy());
            request.joinReady();
            assert(pools==1 && closed==0);
        }
        status=404;
        assert(request.start(get,false));
        request.pump();
        assert(!request.ok && closed==1);
        request.joinReady();
        assert(request.start(get,false));
        request.finish();
        assert(!request.busy() && !request.ready() && closed==2);
        status=200;
        assert(request.start(get,false));
        request.pump();
        assert(request.ok && pools==3);
        assert(request.start(get,true) && closed==3);
        request.pump();
        assert(!request.ok && closed==4);
        assert(request.start(get,false));
        request.pump();
        assert(request.ok && pools==5);
    }
    assert(closed==pools);
    curl_global_cleanup();
    puts("PASS: seek preview connection pool lifetime, cancellation, failed responses and metadata isolation");
}
