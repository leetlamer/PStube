#include <assert.h>
#include <stdio.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <errno.h>
#include <unistd.h>
#include <time.h>
#include <curl/curl.h>
extern "C" {
#include <libavformat/avio.h>
#include <libavutil/error.h>
}
namespace pstube_native{using Log=void(*)(const char*,...);}
int sceKernelUsleep(unsigned us){return usleep(us);}
#undef curl_easy_setopt
#undef curl_easy_getinfo
CURLcode mockSetOption(CURL*,int,...);CURLcode mockGetInfo(CURL*,int,...);
#define curl_easy_setopt mockSetOption
#define curl_easy_getinfo mockGetInfo
#define PSTUBE_HTTP_HOST
static bool rejectRing=false;
void* streamTestMalloc(size_t size){if(rejectRing && size==2u*1024*1024)return nullptr;return malloc(size);}
#define malloc streamTestMalloc
#include "http_stream.h"
#undef malloc
using namespace pstube_native;
struct MockCurl {
    curl_write_callback body=nullptr,header=nullptr;curl_xferinfo_callback progress=nullptr;
    void* bodyArg=nullptr;void* headerArg=nullptr;void* progressArg=nullptr;bool fail=false;long status=0,totalTimeout=-1,connectTimeout=-1,lowSpeedTime=-1;
};
#undef curl_easy_setopt
#undef curl_easy_getinfo
extern "C" CURL* curl_easy_init(){return reinterpret_cast<CURL*>(new MockCurl);}
extern "C" void curl_easy_cleanup(CURL* c){delete reinterpret_cast<MockCurl*>(c);}
CURLcode mockSetOption(CURL* c,int option,...){auto& m=*reinterpret_cast<MockCurl*>(c);va_list a;va_start(a,option);
 switch(option){case CURLOPT_TIMEOUT:m.totalTimeout=va_arg(a,long);assert(m.totalTimeout==0);break;
 case CURLOPT_CONNECTTIMEOUT:m.connectTimeout=va_arg(a,long);assert(m.connectTimeout>0);break;
 case CURLOPT_LOW_SPEED_TIME:m.lowSpeedTime=va_arg(a,long);assert(m.lowSpeedTime==3);break;
 case CURLOPT_URL:m.fail=strstr(va_arg(a,const char*),"fail")!=nullptr;break;
 case CURLOPT_WRITEFUNCTION:m.body=va_arg(a,curl_write_callback);break;case CURLOPT_HEADERFUNCTION:m.header=va_arg(a,curl_write_callback);break;
 case CURLOPT_XFERINFOFUNCTION:m.progress=va_arg(a,curl_xferinfo_callback);break;
 case CURLOPT_WRITEDATA:m.bodyArg=va_arg(a,void*);break;case CURLOPT_HEADERDATA:m.headerArg=va_arg(a,void*);break;case CURLOPT_XFERINFODATA:m.progressArg=va_arg(a,void*);break;default:break;}
 va_end(a);return CURLE_OK;}
CURLcode mockGetInfo(CURL* c,int info,...){va_list a;va_start(a,info);*va_arg(a,long*)=reinterpret_cast<MockCurl*>(c)->status;va_end(a);return CURLE_OK;}
// getinfo needs a named last parameter for standard varargs.
extern "C" CURLcode curl_easy_perform(CURL* c){auto& m=*reinterpret_cast<MockCurl*>(c);assert(m.totalTimeout==0 && m.connectTimeout==3 && m.lowSpeedTime==3);m.status=m.fail?403:200;
 char header[256];int n=snprintf(header,sizeof(header),"HTTP/1.1 %ld OK\r\n",m.status);m.header(header,1,n,m.headerArg);
 if(m.fail)return CURLE_HTTP_RETURNED_ERROR;
 char length[]="Content-Length: 6291456\r\n";m.header(length,1,strlen(length),m.headerArg);
 char data[16384];for(size_t at=0;at<6u*1024*1024;at+=sizeof(data)){
  if(m.progress(m.progressArg,0,0,0,0))return CURLE_ABORTED_BY_CALLBACK;
  for(size_t i=0;i<sizeof(data);++i)data[i]=static_cast<char>((at+i)%251);
  if(m.body(data,1,sizeof(data),m.bodyArg)!=sizeof(data))return CURLE_WRITE_ERROR;
  if(at && at%(1024*1024)==0)usleep(20000);
 }return CURLE_OK;}
uint64_t timer(){timespec t{};clock_gettime(CLOCK_MONOTONIC,&t);return uint64_t(t.tv_sec)*1000000+t.tv_nsec/1000;}
char lastResult[1024]{};
void log(const char* f,...){va_list a;va_start(a,f);vsnprintf(lastResult,sizeof(lastResult),f,a);va_end(a);puts(lastResult);}
int main(){
 {HttpStream stream(log,timer);assert(stream.start("http://mock/fixture"));usleep(6500000);uint8_t bytes[65536];uint64_t at=0;int n;
  while((n=stream.read(bytes,sizeof(bytes)))>0){for(int i=0;i<n;++i)assert(bytes[i]==(at+i)%251);at+=n;usleep(1000);}
  assert(n==AVERROR_EOF && at==6u*1024*1024 && stream.size()==6291456 && stream.finish(false));
  assert(strstr(lastResult,"ring_peak=2097152"));}
 {HttpStream stream(log,timer);assert(stream.start("http://mock/cancel"));uint8_t bytes[65536];assert(stream.read(bytes,sizeof(bytes))>0);
  uint64_t begin=timer();assert(stream.finish(true));assert(timer()-begin<2000000);assert(stream.read(bytes,sizeof(bytes))==AVERROR_EXIT);}
 {HttpStream stream(log,timer);assert(stream.start("http://mock/fail"));uint8_t byte;assert(stream.read(&byte,1)==AVERROR(EIO));assert(!stream.finish(false));}
 {HttpStream stream(log,timer);rejectRing=true;assert(!stream.start("http://mock/fixture") && strstr(lastResult,"reason=ring_allocation"));rejectRing=false;}
 puts("PASS: mocked HTTP chunk integrity, bounded backpressure, EOF, cancellation and HTTP failure");}
