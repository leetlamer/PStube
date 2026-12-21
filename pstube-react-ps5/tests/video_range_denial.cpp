#include <cassert>
#include <cerrno>
#include <cstring>
#include <string>
#include <vector>
#include <type_traits>
#include <curl/curl.h>
extern "C" {
#include <libavformat/avio.h>
#include <libavutil/error.h>
}
namespace pstube_native {
using Log=void(*)(const char*,...);
static void quiet(const char*,...){}
static void sceKernelUsleep(unsigned){}
}
#define PSTUBE_HTTP_HOST
#include "../experimental/native-decoder/native_tls.h"

// Exercise the real range reader, replacing only the transport callbacks.
static curl_write_callback onHeader=nullptr,onBody=nullptr;
static void* context=nullptr;
static std::string range;
static std::vector<int> replies;
static size_t calls=0;
static std::vector<long> versions;
template<class T> static CURLcode configure(CURL*,CURLoption option,T value){
    if constexpr(std::is_same_v<T,long>){if(option==CURLOPT_HTTP_VERSION)versions.push_back(value);}
    if constexpr(std::is_same_v<T,curl_write_callback>){
        if(option==CURLOPT_HEADERFUNCTION)onHeader=value;
        if(option==CURLOPT_WRITEFUNCTION)onBody=value;
    }
    if constexpr(std::is_convertible_v<T,void*>){
        if(option==CURLOPT_HEADERDATA)context=value;
    }
    if constexpr(std::is_same_v<T,char*>){
        if(option==CURLOPT_RANGE)range=value;
    }
    return CURLE_OK;
}
static std::string expectedRange;
static uint64_t totalBytes=0;
static CURLcode transfer(CURL*){
    assert(context && onHeader && onBody && calls<replies.size());
    assert(range==expectedRange);
    int status=replies[calls++];
    if(status<0)return static_cast<CURLcode>(-status);
    auto send=[](std::string line){return onHeader(line.data(),1,line.size(),context)==line.size();};
    assert(send("HTTP/2 "+std::to_string(status)+"\r\n"));
    if(status!=206){
        // The console saw status 403, header_error 4 and curl 23 together.
        assert(!send("Content-Length: 0\r\n"));
        return CURLE_WRITE_ERROR;
    }
    assert(send("Content-Range: bytes "+expectedRange+"/"+std::to_string(totalBytes)+"\r\n"));
    assert(send("Content-Length: 524288\r\n"));
    std::string block(524288,'a');
    assert(onBody(block.data(),1,block.size(),context)==block.size());
    return CURLE_OK;
}
#undef curl_easy_setopt
#define curl_easy_setopt configure
#define curl_easy_perform transfer
#include "../experimental/native-decoder/http_range_reader.h"
#undef curl_easy_perform
#undef curl_easy_setopt

static void check(std::vector<int> statuses,bool denied,bool success,bool cancel=false,uint64_t offset=19922944){
    using namespace pstube_native;
    calls=0;replies=statuses;
    totalBytes=offset==19922944?151493967:73472905;
    expectedRange=std::to_string(offset)+"-"+std::to_string(offset+524287);
    HttpRangeReader reader(quiet,totalBytes);
    assert(reader.setRecoveryRetries(2));
    assert(reader.openHttps("https://media.googlevideo.com/test","fixture","fixture"));
    assert(reader.seek(offset,SEEK_SET)==int64_t(offset));
    if(cancel)reader.cancel();
    uint8_t byte=0;
    int rc=reader.read(&byte,1);
    assert(rc==(cancel?AVERROR_EXIT:success?1:AVERROR(EIO)));
    assert(calls==statuses.size() && (!success || byte=='a'));
    reader.cancel();
    reader.close();
    assert(reader.videoRangeDenied()==denied);
}
int main(){
    assert(curl_global_init(CURL_GLOBAL_DEFAULT)==CURLE_OK);
    check({403},true,false,false,9437184);
    check({403},true,false);
    check({503,503,206},false,true);
    check({503,403},true,false);
    check({403},true,false,false,0);
    check({403},true,false,false,1048576);
    check({429,429,429},false,false);
    check({401},false,false);
    check({},false,false,true);
    using namespace playbackNetwork;
    assert(window(2160,Compatibility)==2u*1024*1024 && window(2160,Http2)==4u*1024*1024);
    assert(window(1440,Standard)==1024*1024 && window(1080,Compatibility)==512*1024);
    for(long v:versions)assert(v==CURL_HTTP_VERSION_1_1);
    active.store(Http2);
    for(int code:{CURLE_HTTP2,CURLE_HTTP2_STREAM}){
        versions.clear();
        check({-code,206},false,true);
        assert(versions.size()==2 && versions[0]==CURL_HTTP_VERSION_2TLS && versions[1]==CURL_HTTP_VERSION_1_1);
    }
    versions.clear();
    check({403},true,false);
    assert(versions.size()==1);
    for(long v:versions)assert(v==CURL_HTTP_VERSION_2TLS);
    curl_global_cleanup();
}
