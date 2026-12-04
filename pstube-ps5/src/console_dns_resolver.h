#pragma once
/* Included after the console platform and network configuration definitions. */
void console_curl_set_network_ca(const char* path){pthread_mutex_lock(&console_network_lock);snprintf(console_network_ca,sizeof(console_network_ca),"%s",path?path:"");pthread_mutex_unlock(&console_network_lock);}
struct console_dns_entry{char host[254];struct in_addr address;time_t expires;unsigned epoch;};
static struct console_dns_entry console_dns_cache[64];
static unsigned console_dns_cursor;
static pthread_mutex_t console_dns_cache_lock=PTHREAD_MUTEX_INITIALIZER;
struct console_dns_body{unsigned char bytes[4096];size_t count;};
static size_t console_dns_write(char* bytes,size_t size,size_t n,void* opaque){struct console_dns_body* out=(struct console_dns_body*)opaque;if(size && n>SIZE_MAX/size)return 0;size_t count=size*n;if(count>sizeof(out->bytes)-out->count)return 0;memcpy(out->bytes+out->count,bytes,count);out->count+=count;return count;}
static int console_network_lookup(const char* name,struct in_addr* address){
    if(inet_pton(AF_INET,name,address)==1)return 0;
    console_network_settings settings;unsigned epoch;char ca[512];pthread_mutex_lock(&console_network_lock);settings=console_network_config;epoch=console_network_epoch;snprintf(ca,sizeof(ca),"%s",console_network_ca);pthread_mutex_unlock(&console_network_lock);
    if(settings.proxy_mode)return console_curl_lookup(name,address);
    if(settings.dns_mode>3 || strlen(name)>253)return EAI_NONAME;
    time_t now=time(NULL);pthread_mutex_lock(&console_dns_cache_lock);for(unsigned i=0;i<64;++i)if(console_dns_cache[i].epoch==epoch && console_dns_cache[i].expires>now && !strcmp(console_dns_cache[i].host,name)){*address=console_dns_cache[i].address;pthread_mutex_unlock(&console_dns_cache_lock);return 0;}pthread_mutex_unlock(&console_dns_cache_lock);
    if(!ca[0] || !settings.dns_mode){
        int result=console_curl_lookup(name,address);
        if(!result && console_curl_network_generation()==epoch){struct console_dns_entry entry;memset(&entry,0,sizeof(entry));snprintf(entry.host,sizeof(entry.host),"%s",name);entry.address=*address;entry.epoch=epoch;entry.expires=now+60;pthread_mutex_lock(&console_dns_cache_lock);console_dns_cache[console_dns_cursor++%64]=entry;pthread_mutex_unlock(&console_dns_cache_lock);}
        return result;
    }
    const char* urls[]={"","https://dns.google/dns-query","https://cloudflare-dns.com/dns-query"};const char* url=settings.dns_mode==3?settings.doh_url:urls[settings.dns_mode];
    CURLU* parsed=curl_url();char* host=NULL;char* port=NULL;int valid=parsed && curl_url_set(parsed,CURLUPART_URL,url,0)==CURLUE_OK && curl_url_get(parsed,CURLUPART_HOST,&host,0)==CURLUE_OK;
    if(valid && curl_url_get(parsed,CURLUPART_PORT,&port,CURLU_DEFAULT_PORT)!=CURLUE_OK)valid=0;
    struct in_addr bootstrap;int rc=EAI_NONAME;if(valid){if(settings.dns_mode==1)valid=inet_pton(AF_INET,"8.8.8.8",&bootstrap)==1;else if(settings.dns_mode==2)valid=inet_pton(AF_INET,"1.1.1.1",&bootstrap)==1;else valid=console_curl_lookup(host,&bootstrap)==0;}
    unsigned char query[272];size_t query_size=pstube_dns_query(name,query,sizeof(query));CURL* easy=valid && query_size?curl_easy_init():NULL;struct curl_slist* resolve=NULL;struct curl_slist* headers=NULL;
    if(easy){char ip[INET_ADDRSTRLEN],entry[320];valid=inet_ntop(AF_INET,&bootstrap,ip,sizeof(ip))!=NULL;if(valid){snprintf(entry,sizeof(entry),"%s:%s:%s",host,port,ip);resolve=curl_slist_append(NULL,entry);headers=curl_slist_append(NULL,"Content-Type: application/dns-message");if(headers){struct curl_slist* next=curl_slist_append(headers,"Accept: application/dns-message");if(next)headers=next;else valid=0;}else valid=0;}
        struct console_dns_body body={{0},0};console_curl_setup(easy);CURLcode option=CURLE_OK;
#define DNS_OPT(key,value) do{if(option==CURLE_OK)option=curl_easy_setopt(easy,key,value);}while(0)
        DNS_OPT(CURLOPT_URL,url);DNS_OPT(CURLOPT_IPRESOLVE,(long)CURL_IPRESOLVE_V4);DNS_OPT(CURLOPT_PROTOCOLS_STR,"https");DNS_OPT(CURLOPT_PROXY,"");DNS_OPT(CURLOPT_RESOLVE,resolve);DNS_OPT(CURLOPT_HTTPHEADER,headers);DNS_OPT(CURLOPT_POSTFIELDS,query);DNS_OPT(CURLOPT_POSTFIELDSIZE,(long)query_size);DNS_OPT(CURLOPT_CAINFO,ca[0]?ca:console_curl_ca_file());DNS_OPT(CURLOPT_SSL_VERIFYPEER,1L);DNS_OPT(CURLOPT_SSL_VERIFYHOST,2L);DNS_OPT(CURLOPT_CONNECTTIMEOUT,3L);DNS_OPT(CURLOPT_TIMEOUT,5L);DNS_OPT(CURLOPT_FORBID_REUSE,1L);DNS_OPT(CURLOPT_FOLLOWLOCATION,0L);DNS_OPT(CURLOPT_HTTP_VERSION,(long)CURL_HTTP_VERSION_1_1);DNS_OPT(CURLOPT_WRITEFUNCTION,console_dns_write);DNS_OPT(CURLOPT_WRITEDATA,&body);
#undef DNS_OPT
        long status=0;CURLcode result=valid && resolve && headers && option==CURLE_OK?curl_easy_perform(easy):CURLE_FAILED_INIT;curl_easy_getinfo(easy,CURLINFO_RESPONSE_CODE,&status);uint32_t ttl=0;unsigned char answer[4];
        if(result==CURLE_OK && status==200 && pstube_dns_answer(body.bytes,body.count,query,query_size,answer,&ttl)){memcpy(address,answer,4);rc=0;if(console_curl_network_generation()!=epoch)rc=EAI_AGAIN;else if(ttl){struct console_dns_entry entry_cache;memset(&entry_cache,0,sizeof(entry_cache));snprintf(entry_cache.host,sizeof(entry_cache.host),"%s",name);entry_cache.address=*address;entry_cache.epoch=epoch;entry_cache.expires=now+(ttl>300?300:ttl);pthread_mutex_lock(&console_dns_cache_lock);console_dns_cache[console_dns_cursor++%64]=entry_cache;pthread_mutex_unlock(&console_dns_cache_lock);}}
        curl_easy_cleanup(easy);
    }
    curl_slist_free_all(resolve);curl_slist_free_all(headers);curl_free(host);curl_free(port);if(parsed)curl_url_cleanup(parsed);return rc;
}
