#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <stdarg.h>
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
#define PSTUBE_NATIVE_HTTPS
#include "http_stream.h"
#include "remote_fixture.h"
using namespace pstube_native;
struct MockCurl {
    curl_write_callback body=nullptr,header=nullptr;curl_xferinfo_callback progress=nullptr;
    void* bodyArg=nullptr;void* headerArg=nullptr;void* progressArg=nullptr;
    bool wrongRange=false,peer=false,host=false,ca=false,https=false,redirectHttps=false,range=false,follow=false;
    long status=206,totalTimeout=-1,connectTimeout=-1,lowSpeedTime=-1;
};
const char* zipPath=nullptr;
#undef curl_easy_setopt
#undef curl_easy_getinfo
extern "C" CURL* curl_easy_init(){return reinterpret_cast<CURL*>(new MockCurl);}
extern "C" void curl_easy_cleanup(CURL* c){delete reinterpret_cast<MockCurl*>(c);}
CURLcode mockSetOption(CURL* c,int option,...){auto& m=*reinterpret_cast<MockCurl*>(c);va_list a;va_start(a,option);
 switch(option){case CURLOPT_TIMEOUT:m.totalTimeout=va_arg(a,long);assert(m.totalTimeout==0);break;
 case CURLOPT_CONNECTTIMEOUT:m.connectTimeout=va_arg(a,long);assert(m.connectTimeout>0);break;
 case CURLOPT_LOW_SPEED_TIME:m.lowSpeedTime=va_arg(a,long);assert(m.lowSpeedTime==3);break;
 case CURLOPT_URL:m.wrongRange=strstr(va_arg(a,const char*),"bad-range")!=nullptr;break;
 case CURLOPT_WRITEFUNCTION:m.body=va_arg(a,curl_write_callback);break;case CURLOPT_HEADERFUNCTION:m.header=va_arg(a,curl_write_callback);break;
 case CURLOPT_XFERINFOFUNCTION:m.progress=va_arg(a,curl_xferinfo_callback);break;
 case CURLOPT_WRITEDATA:m.bodyArg=va_arg(a,void*);break;case CURLOPT_HEADERDATA:m.headerArg=va_arg(a,void*);break;case CURLOPT_XFERINFODATA:m.progressArg=va_arg(a,void*);break;
 case CURLOPT_SSL_VERIFYPEER:m.peer=va_arg(a,long)==1;break;case CURLOPT_SSL_VERIFYHOST:m.host=va_arg(a,long)==2;break;
 case CURLOPT_CAINFO:{const char* ca=va_arg(a,const char*);m.ca=!strcmp(ca,"/mock-ca") || !strcmp(ca,"/app0/fixtures/pstube-ca.pem");}break;
 case CURLOPT_PROTOCOLS_STR:m.https=!strcmp(va_arg(a,const char*),"https");break;
 case CURLOPT_REDIR_PROTOCOLS_STR:m.redirectHttps=!strcmp(va_arg(a,const char*),"https");break;
 case CURLOPT_RANGE:{const char* value=va_arg(a,const char*);char expected[80];snprintf(expected,sizeof(expected),"%llu-%llu",(unsigned long long)RemoteOffset,(unsigned long long)(RemoteOffset+RemoteWireBytes-1));m.range=!strcmp(value,expected);break;}
 case CURLOPT_FOLLOWLOCATION:m.follow=va_arg(a,long)==1;break;default:break;}
 va_end(a);return CURLE_OK;}
CURLcode mockGetInfo(CURL* c,int info,...){va_list a;va_start(a,info);*va_arg(a,long*)=info==CURLINFO_SSL_VERIFYRESULT?0:reinterpret_cast<MockCurl*>(c)->status;va_end(a);return CURLE_OK;}
extern "C" CURLcode curl_easy_perform(CURL* c){auto& m=*reinterpret_cast<MockCurl*>(c);assert(m.totalTimeout==0 && m.connectTimeout==10 && m.lowSpeedTime==3);assert(m.peer && m.host && m.ca && m.https && m.redirectHttps && m.range && m.follow);
 char header[256];int n=snprintf(header,sizeof(header),"HTTP/1.1 206 Partial Content\r\n");m.header(header,1,n,m.headerArg);
 n=snprintf(header,sizeof(header),"Content-Range: bytes %llu-%llu/60000000\r\n",(unsigned long long)(RemoteOffset+(m.wrongRange?1:0)),(unsigned long long)(RemoteOffset+RemoteWireBytes-1));m.header(header,1,n,m.headerArg);
 n=snprintf(header,sizeof(header),"Content-Length: %llu\r\n",(unsigned long long)RemoteWireBytes);m.header(header,1,n,m.headerArg);
 FILE* file=fopen(zipPath,"rb");assert(file);assert(!fseeko(file,RemoteOffset,SEEK_SET));char bytes[4096];uint64_t at=0;
 CURLcode result=CURLE_OK;
 while(at<RemoteWireBytes){if(m.progress(m.progressArg,0,0,0,0)){result=CURLE_ABORTED_BY_CALLBACK;break;}
  size_t count=RemoteWireBytes-at;size_t fragment=1+(at*17+73)%sizeof(bytes);if(count>fragment)count=fragment;assert(fread(bytes,1,count,file)==count);
  if(m.body(bytes,1,count,m.bodyArg)!=count){result=CURLE_WRITE_ERROR;break;}at+=count;
 }fclose(file);return result;}
uint64_t timer(){timespec t{};clock_gettime(CLOCK_MONOTONIC,&t);return uint64_t(t.tv_sec)*1000000+t.tv_nsec/1000;}
void log(const char* f,...){va_list a;va_start(a,f);vprintf(f,a);puts("");va_end(a);}
void configure(HttpStream& s,bool badCrc=false){assert(s.configureRemote("/mock-ca",RemoteOffset,RemoteWireBytes,RemoteMediaBytes,RemoteCrc^(badCrc?1:0)));}
int main(int argc,char** argv){assert(argc==3);zipPath=argv[1];
 {HttpStream stream(log,timer);configure(stream);assert(stream.start("https://mock/fixture"));usleep(100000);FILE* original=fopen(argv[2],"rb");assert(original);
  uint8_t actual[65536],expected[65536];uint64_t total=0;int n;
  while((n=stream.read(actual,sizeof(actual)))>0){assert(fread(expected,1,n,original)==static_cast<size_t>(n));assert(!memcmp(actual,expected,n));total+=n;}
  assert(n==AVERROR_EOF && total==RemoteMediaBytes && stream.size()==static_cast<int64_t>(RemoteMediaBytes) && stream.finish(false));fclose(original);}
 {HttpStream stream(log,timer);configure(stream);assert(stream.start("https://mock/bad-range"));uint8_t byte;assert(stream.read(&byte,1)==AVERROR(EIO));assert(!stream.finish(false));}
 {HttpStream stream(log,timer);configure(stream,true);assert(stream.start("https://mock/bad-crc"));uint8_t bytes[65536];int n;while((n=stream.read(bytes,sizeof(bytes)))>0){}assert(n==AVERROR(EIO));assert(!stream.finish(false));}
 {HttpStream stream(log,timer);configure(stream);assert(stream.start("https://mock/cancel"));uint8_t bytes[65536];assert(stream.read(bytes,sizeof(bytes))>0);uint64_t begin=timer();assert(stream.finish(true));assert(timer()-begin<2000000);}
 puts("PASS: actual release-member inflate/byte identity, HTTPS option assertions, range/CRC rejection and cancellation through mocked transport");
}
