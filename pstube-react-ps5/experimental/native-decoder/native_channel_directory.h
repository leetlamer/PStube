#pragma once
#include "catalog_stream.h"
#include <atomic>
#include <pthread.h>
#include <set>

namespace pstube_native {
class NativeChannelDirectory {
    Log log;
    smarttube::Request initial;
    pthread_t thread{};
    bool started=false;
    pthread_mutex_t mutex=PTHREAD_MUTEX_INITIALIZER;
    std::vector<smarttube::Video> incoming;
    std::set<std::string> seen;
    bool pageHasChannels=false;

    static void publish(void* context,smarttube::Video&& channel){
        auto& self=*static_cast<NativeChannelDirectory*>(context);
        self.pageHasChannels=true;
        if(self.cancel.load() || !self.seen.insert(channel.id).second)return;
        pthread_mutex_lock(&self.mutex);
        self.incoming.push_back(std::move(channel));
        pthread_mutex_unlock(&self.mutex);
    }
    bool fetch(const smarttube::Request& request,std::string& token){
        pageHasChannels=false;
        CatalogStream parser(log,1,false,1);
        parser.streamChannels(publish,this);
        std::string unused;
        bool complete=ytFetch(request,unused,log,&cancel,CatalogStream::DirectoryWireLimit,
                              CatalogStream::write,&parser) && parser.finish();
        token=parser.continuation;
        log("native_channel_directory_page complete=%d bytes=%zu unique=%zu continuation=%d",
            complete,parser.received,seen.size(),!token.empty());
        return complete;
    }
    void load(){
        std::string token;
        bool complete=fetch(initial,token);
        std::set<std::string> used;
        const auto base=initial.body.find(",\"browseId\"");
        while(complete && !cancel.load() && !token.empty() && base!=std::string::npos && used.insert(token).second){
            auto next=initial;
            next.body=initial.body.substr(0,base)+",\"continuation\":"+smarttube::quoteJson(token)+"}";
            complete=fetch(next,token);
            if(!pageHasChannels)break;
        }
        if(seen.empty() && !cancel.load()){
            auto guide=smarttube::featureRequest("guide","",initial.authorization);
            guide.clientNumber="1";guide.clientVersion="2.20260917.01.00";guide.userAgent="Mozilla/5.0";
            guide.body=R"({"context":{"client":{"clientName":"WEB","clientVersion":"2.20260917.01.00","hl":"en","gl":"US"}}})";
            complete=fetch(guide,token);
        }
        success=complete && !seen.empty();
        log("native_channel_directory_done complete=%d unique=%zu cancelled=%d",complete,seen.size(),cancel.load());
        done.store(true);
    }
public:
    std::atomic<bool> cancel{false},done{false};
    bool success=false;
    NativeChannelDirectory(Log logger,smarttube::Request request):log(logger),initial(std::move(request)){}
    bool start(){
        pthread_attr_t attr;
        if(pthread_attr_init(&attr))return false;
        started=!pthread_attr_setstacksize(&attr,1024*1024) && !pthread_create(&thread,&attr,
            +[](void* self)->void*{static_cast<NativeChannelDirectory*>(self)->load();return nullptr;},this);
        pthread_attr_destroy(&attr);
        return started;
    }
    void collect(std::vector<smarttube::Video>& rail){
        std::vector<smarttube::Video> rows;
        pthread_mutex_lock(&mutex);
        rows.swap(incoming);
        pthread_mutex_unlock(&mutex);
        for(auto& row:rows)rail.push_back(std::move(row));
    }
    ~NativeChannelDirectory(){
        cancel=true;
        if(started)pthread_join(thread,nullptr);
        pthread_mutex_destroy(&mutex);
    }
};
}
