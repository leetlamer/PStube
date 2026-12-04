#include "console_curl.h"
#include "dns_wire.h"
#include <arpa/inet.h>
#include <netdb.h>
#include <pthread.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cstdarg>
#include <cassert>
#include <ctime>
#include <vector>
#include <string>
static pthread_mutex_t console_network_lock=PTHREAD_MUTEX_INITIALIZER;
static console_network_settings console_network_config{};
static unsigned console_network_epoch=1;
static char console_network_ca[512]="fixture-ca.pem";
static unsigned systemLookups=0,requests=0,setupCalls=0;
static unsigned fault=0;
static int console_curl_lookup(const char*,struct in_addr* address){++systemLookups;return inet_pton(AF_INET,"192.0.2.10",address)==1?0:EAI_NONAME;}
extern "C" unsigned console_curl_network_generation(){return console_network_epoch;}
extern "C" const char* console_curl_ca_file(){return "fixture-default-ca.pem";}
extern "C" void console_curl_setup(CURL*){++setupCalls;}
struct Handle{std::string url,resolve;curl_write_callback write=nullptr;void* output=nullptr;const unsigned char* query=nullptr;long querySize=0,status=0;bool peer=false,host=false,ca=false,proxy=false,bounded=false,https=false,noRedirect=false,close=false;};
#undef curl_easy_setopt
#undef curl_easy_getinfo
static CURLcode dnsOption(CURL* easy,int key,...){auto& h=*reinterpret_cast<Handle*>(easy);va_list args;va_start(args,key);switch(key){case CURLOPT_URL:h.url=va_arg(args,const char*);break;case CURLOPT_RESOLVE:{auto* list=va_arg(args,curl_slist*);h.resolve=list?list->data:"";break;}case CURLOPT_POSTFIELDS:h.query=va_arg(args,const unsigned char*);break;case CURLOPT_POSTFIELDSIZE:h.querySize=va_arg(args,long);break;case CURLOPT_WRITEFUNCTION:h.write=va_arg(args,curl_write_callback);break;case CURLOPT_WRITEDATA:h.output=va_arg(args,void*);break;case CURLOPT_CAINFO:h.ca=!strcmp(va_arg(args,const char*),"fixture-ca.pem");break;case CURLOPT_SSL_VERIFYPEER:h.peer=va_arg(args,long)==1;break;case CURLOPT_SSL_VERIFYHOST:h.host=va_arg(args,long)==2;break;case CURLOPT_PROXY:h.proxy=!strcmp(va_arg(args,const char*),"");break;case CURLOPT_TIMEOUT:h.bounded=va_arg(args,long)<=5;break;case CURLOPT_PROTOCOLS_STR:h.https=!strcmp(va_arg(args,const char*),"https");break;case CURLOPT_FOLLOWLOCATION:h.noRedirect=va_arg(args,long)==0;break;case CURLOPT_FORBID_REUSE:h.close=va_arg(args,long)==1;break;default:break;}va_end(args);return CURLE_OK;}
static CURLcode info(CURL* easy,int key,...){assert(key==CURLINFO_RESPONSE_CODE);va_list args;va_start(args,key);*va_arg(args,long*)=reinterpret_cast<Handle*>(easy)->status;va_end(args);return CURLE_OK;}
extern "C" CURL* curl_easy_init(){return reinterpret_cast<CURL*>(new Handle);}
extern "C" void curl_easy_cleanup(CURL* easy){delete reinterpret_cast<Handle*>(easy);}
extern "C" CURLcode curl_easy_perform(CURL* easy){auto& h=*reinterpret_cast<Handle*>(easy);++requests;assert(h.peer && h.host && h.ca && h.proxy && h.bounded && h.https && h.noRedirect && h.close && h.query && h.querySize>16 && !h.resolve.empty());if(h.url.find("dns.google")!=std::string::npos)assert(h.resolve=="dns.google:443:8.8.8.8");if(h.url.find("cloudflare")!=std::string::npos)assert(h.resolve=="cloudflare-dns.com:443:1.1.1.1");if(fault==1)return CURLE_OPERATION_TIMEDOUT;h.status=fault==2?500:200;std::vector<unsigned char> reply(h.query,h.query+h.querySize);reply[2]=0x81;reply[3]=fault==3?0x83:0x80;reply[7]=1;const unsigned char answer[]={0xc0,0x0c,0,1,0,1,0,0,0,60,0,4,203,0,113,9};reply.insert(reply.end(),answer,answer+sizeof(answer));if(fault==4)reply[h.querySize+9]=0;assert(h.write(reinterpret_cast<char*>(reply.data()),1,reply.size(),h.output)==reply.size());return CURLE_OK;}
#define curl_easy_setopt dnsOption
#define curl_easy_getinfo info
#include "console_dns_resolver.h"
#undef curl_easy_setopt
#undef curl_easy_getinfo
int main(){struct in_addr address{};console_network_config.dns_mode=1;assert(!console_network_lookup("video.example",&address) && requests==1 && systemLookups==0 && setupCalls==1);assert(!console_network_lookup("video.example",&address) && requests==1);++console_network_epoch;assert(!console_network_lookup("video.example",&address) && requests==2);for(unsigned mode:{1u,2u,3u}){fault=mode;++console_network_epoch;unsigned before=systemLookups;assert(console_network_lookup("bad.example",&address)!=0 && systemLookups==before);}fault=4;++console_network_epoch;unsigned uncached=requests;assert(!console_network_lookup("zero-ttl.example",&address) && !console_network_lookup("zero-ttl.example",&address) && requests==uncached+2);fault=0;console_network_config.dns_mode=2;++console_network_epoch;assert(!console_network_lookup("cloud.example",&address));console_network_config.dns_mode=3;strcpy(console_network_config.doh_url,"https://custom.example/dns-query");++console_network_epoch;unsigned before=systemLookups;assert(!console_network_lookup("custom-target.example",&address) && systemLookups==before+1);console_network_config.proxy_mode=3;before=systemLookups;assert(!console_network_lookup("proxy.example",&address) && systemLookups==before+1);before=requests;assert(!console_network_lookup("192.0.2.1",&address) && requests==before);console_network_config.proxy_mode=0;console_network_config.dns_mode=0;++console_network_epoch;before=systemLookups;assert(!console_network_lookup("www.youtube.com",&address) && systemLookups==before+1);assert(!console_network_lookup("www.youtube.com",&address) && systemLookups==before+1);++console_network_epoch;assert(!console_network_lookup("www.youtube.com",&address) && systemLookups==before+2);puts("PASS: system DNS shared across handles and invalidated on settings changes");puts("PASS: explicit DoH native setup, bootstrap, verified TLS, cache/epoch invalidation, custom resolver, proxy DNS and no silent system fallback on errors");}
