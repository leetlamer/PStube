#pragma once
#include <curl/curl.h>
#include <atomic>
#include <pthread.h>
#ifdef PSTUBE_NATIVE_HTTPS
#include <zlib.h>
#include <limits.h>
#endif
#ifndef PSTUBE_HTTP_HOST
#include "../../src/console_curl.h"
#include "native_tls.h"
#endif
namespace pstube_native {
class HttpStream {
    Log log;uint64_t (*clockUs)();pthread_mutex_t mutex=PTHREAD_MUTEX_INITIALIZER;
    pthread_t thread{};bool started=false;std::atomic<bool> cancelFlag{false},done{false},failed{false};
    static constexpr size_t Capacity=2u*1024*1024,Startup=256u*1024;
    uint8_t* ring=nullptr;size_t head=0,count=0,peak=0;bool primed=false;
    uint64_t received=0,consumed=0,waitUs=0,longWaits=0;int64_t length=-1;long status=0;CURLcode result=CURLE_OK;
    char url[256]{};
#ifdef PSTUBE_NATIVE_HTTPS
    unsigned stallCount=0;bool injectStalls=false;uint64_t nextStall=6u*1024*1024;
    bool plainIntegrity=false;uint64_t plainExpectedBytes=0;uint32_t plainExpectedCrc=0;
    bool remote=false,inflateReady=false,inflateEnded=false,rangeMatched=false;
    char caPath[256]{},range[80]{};z_stream inflater{};
    uint64_t rangeStart=0,wireExpected=0,rawExpected=0,wireReceived=0;
    uLong deliveredCrc=0;uint64_t readCalls=0,shortReads=0;
    uint32_t crcExpected=0;uLong actualCrc=0;long tlsVerify=-1;char curlError[CURL_ERROR_SIZE]{};
#endif
    static int progress(void* p,curl_off_t,curl_off_t,curl_off_t,curl_off_t){return static_cast<HttpStream*>(p)->cancelFlag.load()?1:0;}
    static size_t header(char* bytes,size_t size,size_t n,void* p){if(size && n>SIZE_MAX/size)return 0;size_t total=size*n;auto& self=*static_cast<HttpStream*>(p);
        char line[512]{};size_t copy=total<511?total:511;memcpy(line,bytes,copy);
        pthread_mutex_lock(&self.mutex);if(!strncmp(line,"HTTP/",5)){char* space=strchr(line,' ');if(space)self.status=strtol(space+1,nullptr,10);
#ifdef PSTUBE_NATIVE_HTTPS
            if(self.remote)self.rangeMatched=false;
#endif
        }
        #ifdef PSTUBE_NATIVE_HTTPS
        if(self.remote && !strncasecmp(line,"Content-Range:",14)){unsigned long long a=0,b=0,totalSize=0;
            if(sscanf(line+14," bytes %llu-%llu/%llu",&a,&b,&totalSize)==3)
                self.rangeMatched=a==self.rangeStart && b==self.rangeStart+self.wireExpected-1 && totalSize>b;
        }
        if(!self.remote && !strncasecmp(line,"Content-Length:",15))self.length=strtoll(line+15,nullptr,10);
#else
        if(!strncasecmp(line,"Content-Length:",15))self.length=strtoll(line+15,nullptr,10);
#endif
        pthread_mutex_unlock(&self.mutex);return total;}
    static size_t plainWrite(char* bytes,size_t size,size_t n,void* p){if(size && n>SIZE_MAX/size)return 0;size_t total=size*n,at=0;auto& self=*static_cast<HttpStream*>(p);
        while(at<total && !self.cancelFlag.load()){
            pthread_mutex_lock(&self.mutex);size_t room=Capacity-self.count;
            size_t amount=total-at;if(amount>room)amount=room;
            if(amount){size_t tail=(self.head+self.count)%Capacity;size_t first=amount;if(first>Capacity-tail)first=Capacity-tail;
                memcpy(self.ring+tail,bytes+at,first);memcpy(self.ring,bytes+at+first,amount-first);self.count+=amount;self.received+=amount;if(self.count>self.peak)self.peak=self.count;at+=amount;}
            pthread_mutex_unlock(&self.mutex);if(!amount)sceKernelUsleep(500);
        }return at==total?total:0;
    }
    static size_t write(char* bytes,size_t size,size_t n,void* p){
#ifdef PSTUBE_NATIVE_HTTPS
        auto& self=*static_cast<HttpStream*>(p);
        if(self.remote){
            if(size && n>SIZE_MAX/size)return 0;size_t total=size*n;
            // Redirect bodies are not part of the selected ZIP member.
            if(self.status>=300 && self.status<400)return total;
            if(self.status!=206 || !self.rangeMatched || total>UINT_MAX ||
               total>self.wireExpected-self.wireReceived || self.inflateEnded)return 0;
            if(self.injectStalls && self.wireReceived>=self.nextStall && self.stallCount<2){
                ++self.stallCount;self.nextStall+=8u*1024*1024;
                self.log("https_injected_stall index=%u duration_us=2200000",self.stallCount);
                for(unsigned i=0;i<220 && !self.cancelFlag.load();++i)sceKernelUsleep(10000);
                if(self.cancelFlag.load())return 0;
            }
            self.wireReceived+=total;self.inflater.next_in=reinterpret_cast<Bytef*>(bytes);self.inflater.avail_in=static_cast<uInt>(total);
            do{uint8_t output[32768];self.inflater.next_out=output;self.inflater.avail_out=sizeof(output);
                int rc=inflate(&self.inflater,Z_NO_FLUSH);size_t produced=sizeof(output)-self.inflater.avail_out;
                if(produced){if(produced>self.rawExpected-self.received || plainWrite(reinterpret_cast<char*>(output),1,produced,p)!=produced)return 0;
                    self.actualCrc=crc32(self.actualCrc,output,static_cast<uInt>(produced));}
                if(rc==Z_STREAM_END){self.inflateEnded=true;if(self.inflater.avail_in)return 0;break;}
                if(rc!=Z_OK && rc!=Z_BUF_ERROR)return 0;
                if(rc==Z_BUF_ERROR && self.inflater.avail_in)return 0;
            }while(self.inflater.avail_in || !self.inflater.avail_out);
            return total;
        }
#endif
        return plainWrite(bytes,size,n,p);
    }
    static void* entry(void* p){static_cast<HttpStream*>(p)->work();return nullptr;}
    void work(){CURL* curl=curl_easy_init();if(!curl){failed=true;done=true;return;}
#ifndef PSTUBE_HTTP_HOST
        console_curl_setup(curl);
#else
        curl_easy_setopt(curl,CURLOPT_NOSIGNAL,1L);
#endif
        curl_easy_setopt(curl,CURLOPT_URL,url);curl_easy_setopt(curl,CURLOPT_PROTOCOLS_STR,"http");curl_easy_setopt(curl,CURLOPT_FOLLOWLOCATION,0L);
        // A progressive transfer can last as long as playback; use stall/connect/read watchdogs, not a total deadline.
        curl_easy_setopt(curl,CURLOPT_PROXY,"");curl_easy_setopt(curl,CURLOPT_CONNECTTIMEOUT,3L);curl_easy_setopt(curl,CURLOPT_TIMEOUT,0L);
#ifdef PSTUBE_NATIVE_HTTPS
        if(remote){curl_easy_setopt(curl,CURLOPT_PROTOCOLS_STR,"https");curl_easy_setopt(curl,CURLOPT_REDIR_PROTOCOLS_STR,"https");
            curl_easy_setopt(curl,CURLOPT_FOLLOWLOCATION,1L);curl_easy_setopt(curl,CURLOPT_MAXREDIRS,5L);
            curl_easy_setopt(curl,CURLOPT_CAINFO,caPath);curl_easy_setopt(curl,CURLOPT_SSL_VERIFYPEER,1L);curl_easy_setopt(curl,CURLOPT_SSL_VERIFYHOST,2L);
            curl_easy_setopt(curl,CURLOPT_CONNECTTIMEOUT,10L);curl_easy_setopt(curl,CURLOPT_TIMEOUT,0L);
            curl_easy_setopt(curl,CURLOPT_RANGE,range);curl_easy_setopt(curl,CURLOPT_ERRORBUFFER,curlError);
        }
#endif
        curl_easy_setopt(curl,CURLOPT_FAILONERROR,1L);curl_easy_setopt(curl,CURLOPT_LOW_SPEED_LIMIT,1024L);curl_easy_setopt(curl,CURLOPT_LOW_SPEED_TIME,3L);
        curl_easy_setopt(curl,CURLOPT_WRITEFUNCTION,write);curl_easy_setopt(curl,CURLOPT_WRITEDATA,this);
        curl_easy_setopt(curl,CURLOPT_HEADERFUNCTION,header);curl_easy_setopt(curl,CURLOPT_HEADERDATA,this);
        curl_easy_setopt(curl,CURLOPT_NOPROGRESS,0L);curl_easy_setopt(curl,CURLOPT_XFERINFOFUNCTION,progress);curl_easy_setopt(curl,CURLOPT_XFERINFODATA,this);
        #ifndef PSTUBE_HTTP_HOST
        result=nativeNetwork(curl);if(result==CURLE_OK)result=curl_easy_perform(curl);
#else
        result=curl_easy_perform(curl);
#endif
        curl_easy_getinfo(curl,CURLINFO_RESPONSE_CODE,&status);
#ifdef PSTUBE_NATIVE_HTTPS
        if(remote)curl_easy_getinfo(curl,CURLINFO_SSL_VERIFYRESULT,&tlsVerify);
#endif
        curl_easy_cleanup(curl);
        bool bad=result!=CURLE_OK || status!=200;
#ifdef PSTUBE_NATIVE_HTTPS
        if(remote)bad=result!=CURLE_OK || status!=206 || !rangeMatched || !inflateEnded ||
            wireReceived!=wireExpected || received!=rawExpected || actualCrc!=crcExpected || tlsVerify!=0;
#endif
        failed=!cancelFlag.load() && bad;
        done=true;
    }
public:
    HttpStream(Log l,uint64_t (*timer)()):log(l),clockUs(timer){}
    ~HttpStream(){finish(true);
#ifdef PSTUBE_NATIVE_HTTPS
        if(inflateReady)inflateEnd(&inflater);
#endif
        free(ring);pthread_mutex_destroy(&mutex);}
#ifdef PSTUBE_NATIVE_HTTPS
    void configurePlainIntegrity(uint64_t bytes,uint32_t crc){plainIntegrity=true;plainExpectedBytes=bytes;plainExpectedCrc=crc;}
    void enableStallTest(){injectStalls=true;}
    bool configureRemote(const char* ca,uint64_t offset,uint64_t wire,uint64_t raw,uint32_t crc){
        if(started || remote || !wire || !raw || wire>UINT64_MAX-offset || strlen(ca)>=sizeof(caPath))return false;
        remote=true;snprintf(caPath,sizeof(caPath),"%s",ca);snprintf(range,sizeof(range),"%llu-%llu",(unsigned long long)offset,(unsigned long long)(offset+wire-1));
        rangeStart=offset;wireExpected=wire;rawExpected=raw;length=static_cast<int64_t>(raw);crcExpected=crc;actualCrc=crc32(0,Z_NULL,0);
        inflateReady=inflateInit2(&inflater,-MAX_WBITS)==Z_OK;return inflateReady;
    }
#endif
    bool start(const char* source){if(!source || strlen(source)>=sizeof(url) || started){log("http_stream_start_failure reason=input_or_state started=%d",started);return false;}snprintf(url,sizeof(url),"%s",source);errno=0;ring=static_cast<uint8_t*>(malloc(Capacity));if(!ring){log("http_stream_start_failure reason=ring_allocation bytes=%zu errno=%d",Capacity,errno);return false;}
        pthread_attr_t attr;int rc=pthread_attr_init(&attr);if(!rc){rc=pthread_attr_setstacksize(&attr,2*1024*1024);if(!rc)rc=pthread_create(&thread,&attr,entry,this);pthread_attr_destroy(&attr);}started=rc==0;log("http_stream_start rc=%d ring_capacity=%zu startup=%zu",rc,Capacity,Startup);return started;}
    int read(uint8_t* output,int amount){if(amount<=0)return AVERROR(EINVAL);uint64_t begin=clockUs(),until=begin+
#ifdef PSTUBE_NATIVE_HTTPS
            (remote?15000000:5000000);
#else
            5000000;
#endif
        for(;;){if(cancelFlag.load())return AVERROR_EXIT;pthread_mutex_lock(&mutex);bool ended=done.load();
            if(!primed && (count>=Startup || ended))primed=true;
            // Present complete AVIO reads during an active transfer. Network callback
            // boundaries must not leak into the container parser as short reads.
            size_t wanted=static_cast<size_t>(amount);if(wanted>Capacity)wanted=Capacity;
            if(primed && count && (count>=wanted || ended)){size_t n=count<static_cast<size_t>(amount)?count:static_cast<size_t>(amount),first=n;if(first>Capacity-head)first=Capacity-head;
                memcpy(output,ring+head,first);memcpy(output+first,ring,n-first);head=(head+n)%Capacity;count-=n;consumed+=n;
#ifdef PSTUBE_NATIVE_HTTPS
                if(remote || plainIntegrity){deliveredCrc=crc32(deliveredCrc,output,static_cast<uInt>(n));++readCalls;if(n<static_cast<size_t>(amount))++shortReads;}
#endif
                uint64_t waited=clockUs()-begin;waitUs+=waited;if(waited>25000)++longWaits;pthread_mutex_unlock(&mutex);return static_cast<int>(n);}
            pthread_mutex_unlock(&mutex);if(ended)return failed.load()?AVERROR(EIO):AVERROR_EOF;if(clockUs()>=until)return AVERROR(ETIMEDOUT);sceKernelUsleep(500);
        }}
    int64_t size(){pthread_mutex_lock(&mutex);int64_t n=length;pthread_mutex_unlock(&mutex);return n;}
    void cancel(){cancelFlag=true;}
    bool finish(bool cancelled){if(!started)return !failed.load();if(cancelled)cancel();pthread_join(thread,nullptr);started=false;
#ifdef PSTUBE_NATIVE_HTTPS
        if(plainIntegrity){bool integrity=consumed==plainExpectedBytes && received==plainExpectedBytes && deliveredCrc==plainExpectedCrc;if(!cancelled && !integrity)failed=true;log("plain_fixture_integrity ok=%d bytes=%llu expected_bytes=%llu crc32=%08lx expected_crc=%08x",integrity,(unsigned long long)consumed,(unsigned long long)plainExpectedBytes,deliveredCrc,plainExpectedCrc);}
        if(remote)log("https_delivered bytes=%llu crc32=%08lx expected=%08x calls=%llu short_reads=%llu",(unsigned long long)consumed,deliveredCrc,crcExpected,(unsigned long long)readCalls,(unsigned long long)shortReads);
        if(remote)log("https_fixture_result ok=%d cancelled=%d curl_rc=%d http_status=%ld tls_verify_result=%ld range_match=%d wire_bytes=%llu wire_expected=%llu media_bytes=%llu crc32=%08lx crc_expected=%08x inflate_end=%d verify_peer=1 verify_host=2",
            !failed.load(),cancelled,static_cast<int>(result),status,tlsVerify,rangeMatched,(unsigned long long)wireReceived,(unsigned long long)wireExpected,(unsigned long long)received,actualCrc,crcExpected,inflateEnded);
#endif
        log("http_stream_result ok=%d cancelled=%d curl_rc=%d http_status=%ld received=%llu consumed=%llu ring_peak=%zu ring_capacity=%zu read_wait_us=%llu long_reads_over_25ms=%llu content_length=%lld",
            !failed.load(),cancelled,static_cast<int>(result),status,(unsigned long long)received,(unsigned long long)consumed,peak,Capacity,(unsigned long long)waitUs,(unsigned long long)longWaits,(long long)length);return !failed.load();}
    static int avRead(void* p,uint8_t* bytes,int n){return static_cast<HttpStream*>(p)->read(bytes,n);}
    static int64_t avSeek(void* p,int64_t,int whence){return whence==AVSEEK_SIZE?static_cast<HttpStream*>(p)->size():AVERROR(ENOSYS);}
};
}
