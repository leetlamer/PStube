#include "../../src/player_features.h"
#include <atomic>
#include <cassert>
#include <cstdio>
#include <curl/curl.h>
#include <fstream>
#include <iterator>
#include <unistd.h>

namespace pstube_native {
using Log=void(*)(const char*,...);
void quiet(const char*,...){}
static unsigned calls=0;
static std::atomic<bool> paused{false},releasePage{false};
static std::string fixture;

bool ytFetch(const smarttube::Request& request,std::string&,Log,std::atomic<bool>* cancel,
             size_t limit,curl_write_callback write,void* parser){
    assert(request.authorization=="Bearer test");
    ++calls;
    auto send=[&](std::string chunk){
        assert(chunk.size()<limit);
        for(size_t i=0;i<chunk.size();i+=83){
            auto count=std::min(size_t(83),chunk.size()-i);
            assert(write(chunk.data()+i,1,count,parser)==count);
        }
    };
    if(!fixture.empty()){send(fixture);return true;}
    send("{\"items\":[");
    auto channel=[&](int i){
        send("{\"tabRenderer\":{\"title\":\"Creator "+std::to_string(i)+"\",\"endpoint\":{\"browseEndpoint\":{\"browseId\":\"FEsubscriptions\",\"params\":\""+std::to_string(i)+"\"}}}}");
    };
    if(calls==1){
        for(int i=0;i<1300;++i){
            if(i)send(",");
            channel(i);
            if(i==15){
                paused=true;
                while(!releasePage.load() && !cancel->load())usleep(500);
                if(cancel->load())return false;
            }
        }
    }else{
        assert(request.body.find("browseId")==std::string::npos);
        assert(request.body.find(calls==2?"\"continuation\":\"NEXT\"":"\"continuation\":\"LAST\"")!=std::string::npos);
        channel(calls==2?1299:1300);
    }
    send("],\"nextContinuationData\":{\"continuation\":\""+std::string(calls==1?"NEXT":"LAST")+"\"}}");
    return true;
}
}
#include "native_channel_directory.h"
int main(int argc,char** argv){
    using namespace pstube_native;
    auto request=smarttube::featureRequest("browse",R"("browseId":"FEsubscriptions")","Bearer test");
    NativeChannelDirectory job(quiet,request);
    assert(job.start());
    for(unsigned i=0;i<5000 && !paused;++i)usleep(1000);
    assert(paused && !job.done);
    std::vector<smarttube::Video> rail;
    job.collect(rail);
    assert(rail.size()==16 && rail.front().title=="Creator 0");
    releasePage=true;
    for(unsigned i=0;i<5000 && !job.done;++i)usleep(1000);
    assert(job.done && job.success);
    job.collect(rail);
    assert(calls==3 && rail.size()==1301 && rail.back().title=="Creator 1300");
    puts("PASS: progressive channel delivery, 1301 unique channels, duplicate-only page and repeated-token termination");
    if(argc==3){
        std::ifstream source(argv[1]);assert(source);
        fixture.assign(std::istreambuf_iterator<char>(source),std::istreambuf_iterator<char>());
        NativeChannelDirectory real(quiet,request);
        assert(real.start());
        for(unsigned i=0;i<5000 && !real.done;++i)usleep(1000);
        assert(real.done && real.success);
        rail.clear();real.collect(rail);
        printf("TV fixture returned %zu unique channels\n",rail.size());
        assert(rail.size()==std::stoul(argv[2]));
    }
}
