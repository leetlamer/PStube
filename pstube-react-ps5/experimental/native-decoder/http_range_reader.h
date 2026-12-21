#pragma once
#include <curl/curl.h>
extern "C" {
#include <libavutil/crc.h>
}
#include "native_tls.h"
#include "vod_adaptation.h"
#include "../../src/playback_network.h"
#include <atomic>
#include <algorithm>
#include <limits.h>
namespace pstube_native {
class HttpRangeReader {
    using SegmentRead=int(*)(void*,uint8_t*,int,std::atomic<bool>&,uint64_t&);
    SegmentRead segmentRead=nullptr;
    void* segmentContext=nullptr;
    size_t windowBytes=512u*1024;uint64_t (*timer)()=nullptr;uint64_t fetchUs=0,maxFetchUs=0,slowFetches=0;
    std::atomic<bool>* externalStop=nullptr;CURL* connection=nullptr;Log log;uint64_t length,position=0,cacheAt=0;size_t cached=0,received=0;
    uint8_t* externalCache=nullptr;uint8_t* cache=nullptr;bool https=false;char redirect[8192]{},url[8192]{},caPath[256]{},agent[1024]{};std::atomic<bool> cancelled{false};bool failed=false,rangeSeen=false,lengthSeen=false;
    bool checksumEnabled=false,checksumSequential=true;uint32_t checksum=0xffffffffu,expectedChecksum=0;uint64_t checksumPosition=0;
    std::atomic<bool> forbidden{false};
    std::atomic<uint64_t> delivery{0};
    int engine=playbackNetwork::Standard;
    bool http1Fallback=false;
    long lastProtocol=0;
    unsigned maxRecoveryRetries=0;uint64_t recoveryRetries=0,recoveredRanges=0;
    uint64_t byteBudget=0;uint64_t actualFirst=0,actualLast=0,actualTotal=0;unsigned headerError=0;
    uint64_t requestAt=0,requestEnd=0,requests=0,wireBytes=0,delivered=0,seeks=0,hits=0;long response=0;
    static bool allowedCdn(const char* source){if(!source || strncmp(source,"https://",8))return false;const char* host=source+8;const char* end=strchr(host,'/');if(!end)return false;size_t n=static_cast<size_t>(end-host);const char* suffix=".googlevideo.com";size_t suffixLength=strlen(suffix);return n>suffixLength && !strncmp(host+n-suffixLength,suffix,suffixLength) && !memchr(host,'@',n) && !memchr(host,':',n) && !memchr(host,'#',n);}
    static int progress(void* p,curl_off_t,curl_off_t,curl_off_t,curl_off_t){auto& self=*static_cast<HttpRangeReader*>(p);if(self.externalStop && self.externalStop->load())self.cancelled=true;return self.cancelled?1:0;}
    static size_t header(char* data,size_t size,size_t n,void* p){auto& s=*static_cast<HttpRangeReader*>(p);if(size && n>SIZE_MAX/size)return 0;size_t count=size*n;
        if(count>=9 && !strncasecmp(data,"Location:",9)){if(s.redirect[0]){s.headerError=5;return 0;}size_t begin=9,end=count;while(begin<end && (data[begin]==' '||data[begin]=='\t'))++begin;while(end>begin && (data[end-1]=='\r'||data[end-1]=='\n'||data[end-1]==' '||data[end-1]=='\t'))--end;
            if(end==begin || end-begin>=sizeof(s.redirect)){s.headerError=5;return 0;}for(size_t i=begin;i<end;++i)if(static_cast<unsigned char>(data[i])<=32 || data[i]=='\\'){s.headerError=5;return 0;}
            memcpy(s.redirect,data+begin,end-begin);s.redirect[end-begin]=0;return count;}
        if(s.response>=300 && s.response<400 && strncmp(data,"HTTP/",5))return count;if(count>=512){if(!strncasecmp(data,"Content-Range:",14) || !strncasecmp(data,"Content-Length:",15) || !strncmp(data,"HTTP/",5)){s.headerError=1;return 0;}return count;}char line[512]{};memcpy(line,data,count);
        if(!strncmp(line,"HTTP/",5)){char* space=strchr(line,' ');if(!space)return 0;s.response=strtol(space+1,nullptr,10);s.rangeSeen=s.lengthSeen=false;}
        else if(!strncasecmp(line,"Content-Range:",14)){unsigned long long first=0,last=0,total=0;int used=0;
            if(s.rangeSeen || sscanf(line+14," bytes %llu-%llu/%llu %n",&first,&last,&total,&used)!=3 || line[14+used]){s.headerError=2;return 0;}
            s.actualFirst=first;s.actualLast=last;s.actualTotal=total;if(first!=s.requestAt || last!=s.requestEnd || total!=s.length){s.headerError=3;return 0;}s.rangeSeen=true;}
        else if(!strncasecmp(line,"Content-Length:",15)){char* end=nullptr;unsigned long long bytes=strtoull(line+15,&end,10);while(*end=='\r'||*end=='\n'||*end==' '||*end=='\t')++end;
            if(s.lengthSeen || *end || bytes!=s.requestEnd-s.requestAt+1){s.headerError=4;return 0;}s.lengthSeen=true;}
        return count;
    }
    static size_t body(char* data,size_t size,size_t n,void* p){auto& s=*static_cast<HttpRangeReader*>(p);if(size && n>SIZE_MAX/size)return 0;size_t count=size*n;
        if(s.cancelled || s.response!=206 || !s.rangeSeen || !s.lengthSeen || count>s.windowBytes-s.received || count>s.requestEnd-s.requestAt+1-s.received)return 0;
        memcpy(s.cache+s.received,data,count);s.received+=count;return count;
    }
    bool fetch(){if(cancelled || failed || !cache || position>=length)return false;requestAt=position/windowBytes*windowBytes;requestEnd=requestAt+windowBytes-1;if(requestEnd>=length)requestEnd=length-1;
        if(byteBudget && (wireBytes>byteBudget || requestEnd-requestAt+1>byteBudget-wireBytes)){failed=true;log("range_byte_budget_exhausted budget=%llu wire_bytes=%llu",(unsigned long long)byteBudget,(unsigned long long)wireBytes);return false;}
        char error[CURL_ERROR_SIZE]{};CURLcode rc=CURLE_FAILED_INIT;unsigned hop=0,retries=0;bool fullTrust=false;uint64_t elapsed=0;for(;;){
        if(byteBudget && (wireBytes>byteBudget || requestEnd-requestAt+1>byteBudget-wireBytes)){failed=true;log("range_retry_byte_budget_exhausted=1");return false;}received=cached=0;rangeSeen=lengthSeen=false;response=0;headerError=0;redirect[0]=0;actualFirst=actualLast=actualTotal=0;char range[80];snprintf(range,sizeof(range),"%llu-%llu",(unsigned long long)requestAt,(unsigned long long)requestEnd);
        if(!connection)connection=curl_easy_init();CURL* curl=connection;if(!curl){failed=true;return false;}
#ifndef PSTUBE_HTTP_HOST
        console_curl_setup(curl);
#endif
        bool configured=curl_easy_setopt(curl,CURLOPT_URL,url)==CURLE_OK && curl_easy_setopt(curl,CURLOPT_PROTOCOLS_STR,https?"https":"http")==CURLE_OK && curl_easy_setopt(curl,CURLOPT_FOLLOWLOCATION,0L)==CURLE_OK && curl_easy_setopt(curl,CURLOPT_PROXY,"")==CURLE_OK && curl_easy_setopt(curl,CURLOPT_NOSIGNAL,1L)==CURLE_OK && curl_easy_setopt(curl,CURLOPT_RANGE,range)==CURLE_OK && curl_easy_setopt(curl,CURLOPT_CONNECTTIMEOUT,3L)==CURLE_OK && curl_easy_setopt(curl,CURLOPT_TIMEOUT,15L)==CURLE_OK && curl_easy_setopt(curl,CURLOPT_LOW_SPEED_LIMIT,1024L)==CURLE_OK && curl_easy_setopt(curl,CURLOPT_LOW_SPEED_TIME,3L)==CURLE_OK && curl_easy_setopt(curl,CURLOPT_FAILONERROR,1L)==CURLE_OK && curl_easy_setopt(curl,CURLOPT_ACCEPT_ENCODING,"identity")==CURLE_OK && curl_easy_setopt(curl,CURLOPT_HTTP_CONTENT_DECODING,0L)==CURLE_OK && curl_easy_setopt(curl,CURLOPT_HEADERFUNCTION,header)==CURLE_OK && curl_easy_setopt(curl,CURLOPT_HEADERDATA,this)==CURLE_OK && curl_easy_setopt(curl,CURLOPT_WRITEFUNCTION,body)==CURLE_OK && curl_easy_setopt(curl,CURLOPT_WRITEDATA,this)==CURLE_OK && curl_easy_setopt(curl,CURLOPT_NOPROGRESS,0L)==CURLE_OK && curl_easy_setopt(curl,CURLOPT_XFERINFOFUNCTION,progress)==CURLE_OK && curl_easy_setopt(curl,CURLOPT_XFERINFODATA,this)==CURLE_OK;
        if(https)configured=configured && curl_easy_setopt(curl,CURLOPT_HTTP_VERSION,playbackNetwork::version(engine,http1Fallback))==CURLE_OK;
        if(https)configured=configured && curl_easy_setopt(curl,CURLOPT_CAINFO,caPath)==CURLE_OK && (fullTrust?nativeTrust(curl):nativeMediaTrust(curl))==CURLE_OK && curl_easy_setopt(curl,CURLOPT_SSL_VERIFYPEER,1L)==CURLE_OK && curl_easy_setopt(curl,CURLOPT_SSL_VERIFYHOST,2L)==CURLE_OK && curl_easy_setopt(curl,CURLOPT_USERAGENT,agent)==CURLE_OK;
        configured=configured && curl_easy_setopt(curl,CURLOPT_ERRORBUFFER,error)==CURLE_OK;
        ++requests;uint64_t begin=timer?timer():0;configured=configured && nativeNetwork(curl)==CURLE_OK;rc=configured?curl_easy_perform(curl):CURLE_FAILED_INIT;elapsed=timer?timer()-begin:0;fetchUs+=elapsed;if(elapsed>maxFetchUs)maxFetchUs=elapsed;if(elapsed>100000)++slowFetches;wireBytes+=received;if(elapsed>250000)log("range_delivery_slow bytes=%zu elapsed_us=%llu response=%ld curl_rc=%d",received,(unsigned long long)elapsed,response,int(rc));
        if(https && configured){
            long protocol=0;
            if(curl_easy_getinfo(curl,CURLINFO_HTTP_VERSION,&protocol)==CURLE_OK && protocol && protocol!=lastProtocol){
                log("media_protocol engine=%d negotiated=%s range_bytes=%zu",engine,protocol==CURL_HTTP_VERSION_2_0?"h2":protocol==CURL_HTTP_VERSION_1_1?"http/1.1":"other",windowBytes);
                lastProtocol=protocol;
            }
        }
        if(rc==CURLE_SSL_CACERT_BADFILE)log("range_trust_load_failed memory_bundle=1 curl_rc=%d detail=%.120s",int(rc),error);
        bool redirectStatus=response==301 || response==302 || response==303 || response==307 || response==308;
        if(redirectStatus && !cancelled && !headerError && (rc==CURLE_OK || rc==CURLE_WRITE_ERROR)){
            bool accepted=https && hop<3 && allowedCdn(redirect);log("range_redirect status=%ld hop=%u accepted=%d",response,hop+1,accepted);
            if(!accepted)break;snprintf(url,sizeof(url),"%s",redirect);++hop;continue;}
        if(https && configured && !fullTrust && !cancelled && !received && !response && rc==CURLE_PEER_FAILED_VERIFICATION){fullTrust=true;log("range_trust_fallback full_existing_bundle=1 verification_enabled=1");curl_easy_cleanup(connection);connection=nullptr;continue;}
        // Repeating an identical refused range delays the player-level refresh.
        bool httpRetry=response==429 || (response>=500 && response<=599);
        bool emptyMemoryFailure=rc==CURLE_OUT_OF_MEMORY && received==0 && response==0;
        bool h2Fault=engine==playbackNetwork::Http2 && !http1Fallback && playbackNetwork::protocolError(rc);
        bool transportRetry=h2Fault || emptyMemoryFailure || rc==CURLE_COULDNT_RESOLVE_HOST || rc==CURLE_COULDNT_RESOLVE_PROXY || rc==CURLE_OPERATION_TIMEDOUT || rc==CURLE_COULDNT_CONNECT || rc==CURLE_RECV_ERROR || rc==CURLE_SEND_ERROR || rc==CURLE_GOT_NOTHING || rc==CURLE_PARTIAL_FILE;
        bool retry=response!=403 && https && configured && allowedCdn(url) && !cancelled && (httpRetry || (transportRetry && !headerError));
        if(retry && retries<maxRecoveryRetries){
            if(h2Fault){http1Fallback=true;log("media_protocol_fallback curl_rc=%d",(int)rc);}
            ++retries;++recoveryRetries;log("range_recovery_retry attempt=%u limit=%u status=%ld rc=%d first=%llu bytes=%llu fresh_connection=1",retries,maxRecoveryRetries,response,(int)rc,(unsigned long long)requestAt,(unsigned long long)(requestEnd-requestAt+1));curl_easy_cleanup(connection);connection=nullptr;
            unsigned waits=retries==1?20:50;for(unsigned i=0;i<waits && !cancelled;++i){if(externalStop && externalStop->load())cancelled=true;if(!cancelled)sceKernelUsleep(10000);}if(!cancelled)continue;}
        break;}

        bool ok=rc==CURLE_OK && response==206 && rangeSeen && lengthSeen && received==requestEnd-requestAt+1;
        if(!ok){
            if(!cancelled){
                failed=true;
                forbidden=https && response==403 && !received && maxRecoveryRetries &&
                    !(externalStop && externalStop->load());
            }
            log("range_fetch_error rc=%d status=%ld first=%llu last=%llu received=%zu cancelled=%d range_seen=%d length_seen=%d header_error=%u actual_first=%llu actual_last=%llu actual_total=%llu expected_total=%llu",static_cast<int>(rc),response,(unsigned long long)requestAt,(unsigned long long)requestEnd,received,cancelled.load(),rangeSeen,lengthSeen,headerError,(unsigned long long)actualFirst,(unsigned long long)actualLast,(unsigned long long)actualTotal,(unsigned long long)length);return false;}
        if(retries){++recoveredRanges;log("range_recovery_success retries=%u first=%llu",retries,(unsigned long long)requestAt);}
        if(!retries && timer && received==windowBytes){
            auto sample=deliverySample(requests,received,elapsed);
            if(sample)delivery.store(sample,std::memory_order_relaxed);
        }
        cacheAt=requestAt;cached=received;return true;
    }
public:
    HttpRangeReader(Log l,uint64_t bytes):log(l),length(bytes){}
    ~HttpRangeReader(){close();}
    void close(){if(connection){curl_easy_cleanup(connection);connection=nullptr;}if(!externalCache)free(cache);cache=nullptr;}
    bool open(const char* source){if(cache || !source || !length || length>INT64_MAX || strlen(source)>=sizeof(url) || (!https && strncmp(source,"http://127.0.0.1:",17)) || (https && !allowedCdn(source)))return false;snprintf(url,sizeof(url),"%s",source);errno=0;cache=externalCache?externalCache:static_cast<uint8_t*>(malloc(windowBytes));if(!cache)log("range_reader_open_failure reason=cache_allocation bytes=%zu errno=%d",windowBytes,errno);return cache!=nullptr;}
    bool openHttps(const char* source,const char* ca,const char* userAgent){
        if(cache || !source || !ca || !userAgent || strlen(ca)>=sizeof(caPath) || strlen(userAgent)>=sizeof(agent) || strncmp(source,"https://",8))return false;
        if(!allowedCdn(source))return false;
        snprintf(caPath,sizeof(caPath),"%s",ca);snprintf(agent,sizeof(agent),"%s",userAgent);https=true;engine=playbackNetwork::active.load();return open(source);
    }
    bool useExternalCache(uint8_t* bytes,size_t size){if(!bytes || cache || externalCache || requests || !configureWindow(size))return false;externalCache=bytes;return true;}
    bool configureWindow(size_t bytes){if(cache || requests || (externalCache && bytes!=windowBytes) || bytes<512u*1024 || bytes>4u*1024*1024 || (bytes&(bytes-1)) || (byteBudget && byteBudget<bytes))return false;windowBytes=bytes;return true;}
    bool setClock(uint64_t (*clock)()){if(requests)return false;timer=clock;return true;}
    bool setCancellationFlag(std::atomic<bool>* flag){if(requests)return false;externalStop=flag;return true;}
    void attachSegmentReader(void* context,SegmentRead read){segmentContext=context;segmentRead=read;}
    bool isSegmented()const{return segmentRead!=nullptr;}
    size_t peekPrefix(uint8_t* output,size_t capacity)const{
        if(!output || !cache || position || cacheAt || failed || cancelled || segmentRead)return 0;
        const size_t count=std::min(capacity,cached);
        memcpy(output,cache,count);
        return count;
    }
    void cancel(){cancelled=true;}
    static void cancelInput(void* p){static_cast<HttpRangeReader*>(p)->cancel();}
    int read(uint8_t* output,int amount){if(externalStop && externalStop->load())cancelled=true;if(amount<=0)return AVERROR(EINVAL);if(cancelled)return AVERROR_EXIT;if(failed)return AVERROR(EIO);if(segmentRead){
            auto& stop=externalStop?*externalStop:cancelled;
            int rc=segmentRead(segmentContext,output,amount,stop,wireBytes);
            if(rc>0){delivered+=unsigned(rc);position+=unsigned(rc);}
            else if(rc!=AVERROR_EOF && rc!=AVERROR_EXIT)failed=true;
            return rc;
        }
        if(position==length)return AVERROR_EOF;size_t at=0;
        while(at<static_cast<size_t>(amount) && position<length){if(cancelled)return at?static_cast<int>(at):AVERROR_EXIT;
            if(!cached || position<cacheAt || position-cacheAt>=cached){if(!fetch())return at?static_cast<int>(at):cancelled?AVERROR_EXIT:AVERROR(EIO);}else ++hits;
            size_t available=cached-static_cast<size_t>(position-cacheAt),n=static_cast<size_t>(amount)-at;if(n>available)n=available;memcpy(output+at,cache+(position-cacheAt),n);if(checksumEnabled){if(position!=checksumPosition)checksumSequential=false;else{checksum=av_crc(av_crc_get_table(AV_CRC_32_IEEE_LE),checksum,output+at,n);checksumPosition+=n;}}position+=n;at+=n;delivered+=n;
        }return static_cast<int>(at);
    }
    int64_t seek(int64_t offset,int whence){if(segmentRead)return AVERROR(ENOSYS);if(whence==AVSEEK_SIZE)return static_cast<int64_t>(length);whence&=~AVSEEK_FORCE;if(cancelled)return AVERROR_EXIT;
        int64_t base=whence==SEEK_SET?0:whence==SEEK_CUR?static_cast<int64_t>(position):whence==SEEK_END?static_cast<int64_t>(length):-1;
        if(base<0 || (offset>0 && base>INT64_MAX-offset) || (offset<0 && offset< -base))return AVERROR(EINVAL);int64_t target=base+offset;if(target<0 || static_cast<uint64_t>(target)>length)return AVERROR(EINVAL);position=static_cast<uint64_t>(target);++seeks;return target;
    }
    bool setRecoveryRetries(unsigned retries){if(requests || retries>2)return false;maxRecoveryRetries=retries;return true;}
    bool setByteBudget(uint64_t bytes){if(requests || bytes<windowBytes)return false;byteBudget=bytes;return true;}
    uint64_t transferredBytes()const{return wireBytes;}
    bool configureSequentialCrc(uint32_t expected){if(requests || position)return false;checksumEnabled=true;expectedChecksum=expected;return true;}
    bool checksumOkay()const{return !checksumEnabled || (checksumSequential && checksumPosition==length && (checksum^0xffffffffu)==expectedChecksum);}
    bool complete()const{return !failed && position==length && checksumOkay();}
    uint64_t lastDelivery()const{return delivery.load(std::memory_order_relaxed);}
    bool healthy()const{return !failed;}
    // Published independently of cancellation so playback can start a single refresh.
    bool videoRangeDenied()const{return forbidden;}
    void report(){log("range_fetch_timing window_bytes=%zu total_us=%llu max_us=%llu over_100ms=%llu",windowBytes,(unsigned long long)fetchUs,(unsigned long long)maxFetchUs,(unsigned long long)slowFetches);log("range_recovery_result limit=%u retries=%llu recovered_ranges=%llu",maxRecoveryRetries,(unsigned long long)recoveryRetries,(unsigned long long)recoveredRanges);if(checksumEnabled)log("range_sequential_crc ok=%d bytes=%llu crc32=%08x expected=%08x",checksumOkay(),(unsigned long long)checksumPosition,checksum^0xffffffffu,expectedChecksum);log("range_reader_result ok=%d cancelled=%d requests=%llu wire_bytes=%llu delivered_bytes=%llu seeks=%llu cache_hits=%llu cache_capacity=%zu source_bytes=%llu",!failed,cancelled.load(),(unsigned long long)requests,(unsigned long long)wireBytes,(unsigned long long)delivered,(unsigned long long)seeks,(unsigned long long)hits,windowBytes,(unsigned long long)length);}
    static int avRead(void* p,uint8_t* bytes,int n){return static_cast<HttpRangeReader*>(p)->read(bytes,n);}
    static int64_t avSeek(void* p,int64_t offset,int whence){return static_cast<HttpRangeReader*>(p)->seek(offset,whence);}
};
}
