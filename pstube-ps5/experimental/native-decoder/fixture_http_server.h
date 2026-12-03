#pragma once
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <sys/select.h>
namespace pstube_native {
class FixtureHttpServer {
    Log log;const char* path;unsigned delayUs,chunkDelayUs;pthread_t thread{};bool started=false;std::atomic<bool> stop{false};
    unsigned stallLimit=~0u;uint64_t firstStall=1024*1024,stallStep=1024*1024;
    int listener=-1;unsigned portNumber=0;uint64_t sent=0,connections=0,stalls=0;
    bool sendAll(int socket,const void* data,size_t bytes){size_t at=0;while(at<bytes && !stop.load()){ssize_t n=send(socket,static_cast<const char*>(data)+at,bytes-at,MSG_NOSIGNAL);if(n<0 && (errno==EINTR || errno==EAGAIN || errno==EWOULDBLOCK))continue;if(n<=0)return false;at+=n;}return at==bytes;}
    static void* entry(void* p){static_cast<FixtureHttpServer*>(p)->work();return nullptr;}
    void work(){while(!stop.load()){
        fd_set set;FD_ZERO(&set);FD_SET(listener,&set);timeval timeout{0,200000};int ready=select(listener+1,&set,nullptr,nullptr,&timeout);if(ready<=0)continue;
        int client=accept(listener,nullptr,nullptr);if(client<0)continue;++connections;timeval ioTimeout{3,0};setsockopt(client,SOL_SOCKET,SO_SNDTIMEO,&ioTimeout,sizeof(ioTimeout));setsockopt(client,SOL_SOCKET,SO_RCVTIMEO,&ioTimeout,sizeof(ioTimeout));
        char request[4096]{};size_t used=0;while(used<sizeof(request)-1 && !strstr(request,"\r\n\r\n")){ssize_t n=recv(client,request+used,sizeof(request)-1-used,0);if(n<=0)break;used+=n;request[used]=0;}
        FILE* file=!strncmp(request,"GET /fixture.webm HTTP/",23)?fopen(path,"rb"):nullptr;
        if(file && !fseeko(file,0,SEEK_END)){off_t fileSize=ftello(file);uint64_t first=0,last=fileSize>0?static_cast<uint64_t>(fileSize)-1:0;bool ranged=false,valid=fileSize>0;
            for(char* line=request;line && *line;){if(!strncasecmp(line,"Range:",6)){if(ranged){valid=false;break;}ranged=true;char* value=line+6;while(*value==' ' || *value=='\t')++value;
                if(strncmp(value,"bytes=",6))valid=false;else{char* end=nullptr;errno=0;unsigned long long a=strtoull(value+6,&end,10);if(errno || end==value+6 || *end!='-' || end[1]<'0' || end[1]>'9')valid=false;
                    else{char* tail=nullptr;unsigned long long b=strtoull(end+1,&tail,10);if(errno || strncmp(tail,"\r\n",2) || a>b || a>=static_cast<uint64_t>(fileSize))valid=false;else{first=a;last=b>=static_cast<uint64_t>(fileSize)?static_cast<uint64_t>(fileSize)-1:b;}}}}
                char* next=strstr(line,"\r\n");line=next?next+2:nullptr;}
            char header[512];int n=0;uint64_t remaining=valid?last-first+1:0;
            if(!valid)n=snprintf(header,sizeof(header),"HTTP/1.1 416 Range Not Satisfiable\r\nContent-Range: bytes */%lld\r\nContent-Length: 0\r\nConnection: close\r\n\r\n",(long long)fileSize);
            else if(ranged)n=snprintf(header,sizeof(header),"HTTP/1.1 206 Partial Content\r\nContent-Type: video/webm\r\nContent-Range: bytes %llu-%llu/%lld\r\nContent-Length: %llu\r\nConnection: close\r\n\r\n",(unsigned long long)first,(unsigned long long)last,(long long)fileSize,(unsigned long long)remaining);
            else n=snprintf(header,sizeof(header),"HTTP/1.1 200 OK\r\nContent-Type: video/webm\r\nContent-Length: %lld\r\nConnection: close\r\n\r\n",(long long)fileSize);
            if(valid && fseeko(file,static_cast<off_t>(first),SEEK_SET))valid=false;
            if(sendAll(client,header,n) && valid){uint8_t buffer[16384];uint64_t bytes=0,nextStall=firstStall;size_t got=0;
                if(ranged)log("fixture_http_range first=%llu last=%llu",(unsigned long long)first,(unsigned long long)last);
                while(!stop.load() && remaining && (got=fread(buffer,1,remaining<sizeof(buffer)?static_cast<size_t>(remaining):sizeof(buffer),file))>0){if(!sendAll(client,buffer,got))break;sent+=got;bytes+=got;remaining-=got;
                    if(chunkDelayUs)sceKernelUsleep(chunkDelayUs);
                    if(delayUs && stalls<stallLimit && bytes>=nextStall){++stalls;log("fixture_http_stall index=%llu duration_us=%u after_bytes=%llu",(unsigned long long)stalls,delayUs,(unsigned long long)bytes);sceKernelUsleep(delayUs);nextStall+=stallStep;}
                }}
        }else{const char* response="HTTP/1.1 404 Not Found\r\nContent-Length: 0\r\nConnection: close\r\n\r\n";sendAll(client,response,strlen(response));}
        if(file)fclose(file);close(client);
    }}
public:
    FixtureHttpServer(Log l,const char* fixture,unsigned delay=200000,unsigned chunkDelay=2500):log(l),path(fixture),delayUs(delay),chunkDelayUs(chunkDelay){}
    void enableTwoStalls(){if(!started){delayUs=2200000;stallLimit=2;firstStall=6u*1024*1024;stallStep=8u*1024*1024;}}
    ~FixtureHttpServer(){finish();}
    bool start(){
        auto volatile socketFn=&socket;auto volatile bindFn=&bind;auto volatile listenFn=&listen;auto volatile selectFn=&select;
        auto volatile acceptFn=&accept;auto volatile sendFn=&send;auto volatile recvFn=&recv;auto volatile nameFn=&getsockname;
        log("fixture_http_imports socket=%d bind=%d listen=%d select=%d accept=%d send=%d recv=%d sockname=%d",socketFn!=nullptr,bindFn!=nullptr,listenFn!=nullptr,selectFn!=nullptr,acceptFn!=nullptr,sendFn!=nullptr,recvFn!=nullptr,nameFn!=nullptr);
        if(!socketFn || !bindFn || !listenFn || !selectFn || !acceptFn || !sendFn || !recvFn || !nameFn)return false;
        listener=socket(AF_INET,SOCK_STREAM,0);if(listener<0){log("fixture_http_socket_failed errno=%d",errno);return false;}if(listener>=FD_SETSIZE){log("fixture_http_fd_out_of_bounds=1");return false;}sockaddr_in address{};address.sin_len=sizeof(address);address.sin_family=AF_INET;address.sin_addr.s_addr=htonl(INADDR_LOOPBACK);address.sin_port=0;
        if(bind(listener,reinterpret_cast<sockaddr*>(&address),sizeof(address)) || listen(listener,2)){log("fixture_http_bind_listen_failed errno=%d",errno);return false;}socklen_t size=sizeof(address);if(getsockname(listener,reinterpret_cast<sockaddr*>(&address),&size)){log("fixture_http_sockname_failed errno=%d",errno);return false;}portNumber=ntohs(address.sin_port);
        pthread_attr_t attr;int rc=pthread_attr_init(&attr);if(!rc){rc=pthread_attr_setstacksize(&attr,512*1024);if(!rc)rc=pthread_create(&thread,&attr,entry,this);pthread_attr_destroy(&attr);}started=rc==0;log("fixture_http_start rc=%d loopback_only=1 port=%u stall_us=%u stall_first_bytes=%llu stall_every_bytes=%llu stall_limit=%u chunk_delay_us=%u",rc,portNumber,delayUs,(unsigned long long)firstStall,(unsigned long long)stallStep,stallLimit,chunkDelayUs);return started;}
    unsigned port()const{return portNumber;}
    void finish(){if(started){stop=true;pthread_join(thread,nullptr);started=false;log("fixture_http_result connections=%llu sent=%llu injected_stalls=%llu",(unsigned long long)connections,(unsigned long long)sent,(unsigned long long)stalls);}if(listener>=0){close(listener);listener=-1;}}
};
}
