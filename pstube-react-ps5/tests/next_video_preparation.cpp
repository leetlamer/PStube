#include "../src/shared/core.h"
#include <atomic>
#include <cassert>
#include <thread>
namespace pstube_native {
using Log=void(*)(const char*,...);
static void quiet(const char*,...){}
static std::atomic<unsigned> calls{0};
static bool slow=false,invalid=false;
static bool ytFetch(const smarttube::Request& request,std::string&,Log,std::atomic<bool>* cancel,
                    size_t,size_t (*write)(char*,size_t,size_t,void*),void* context,long timeout){
    ++calls;
    assert(!request.httpGet && request.url.find("/next")!=std::string::npos);
    assert(request.authorization=="Bearer test-user");
    assert(timeout==(cancel?3:5));
    if(slow && cancel){
        while(!cancel->load())std::this_thread::yield();
        return false;
    }
    std::string body=invalid?"{}":R"({"videoOwnerRenderer":{"title":{"simpleText":"Test channel"}}})";
    return write(body.data(),1,body.size(),context)==body.size();
}
}
#include "../experimental/native-decoder/next_video_preparation.h"
int main(){
    using namespace pstube_native;
    assert(nativeWorkerAttributes.prepare());
    NextVideoPreparation preparation(quiet);
    smarttube::PlayerFeatures details;
    const std::string id="abcdefghijk",user="test-user";
    for(unsigned i=0;i<6;++i){
        slow=i==4;
        invalid=i==5;
        preparation.plan(id);
        preparation.poll(1000000,20000000,20000000,user);
        preparation.poll(14000000,20000000,15000000,user);
        preparation.poll(19000000,20000000,20000000,user);
        assert(calls==i);
        for(int n=0;n<3;++n)preparation.poll(14000000,20000000,20000000,user);
        preparation.finish(i!=3);
        assert(calls==i+1);
        preparation.plan("12345678901");
        if(i==0)preparation.beginSelected(id,user);
        assert(preparation.take(i==1?"12345678901":id,i==2?"other":user,details)==(i==0));
        assert(!preparation.take(id,user,details));
        if(i==0)assert(details.channelName=="Test channel");
    }
    invalid=false;
    assert(fetchVideoDetails(id,user,quiet,details) && calls==7);
    preparation.beginSelected(id,user);
    preparation.beginSelected(id,user);
    assert(preparation.take(id,user,details) && calls==8);
    assert(details.channelName=="Test channel" && !preparation.take(id,user,details));
    slow=true;
    preparation.beginSelected(id,user);
    assert(!preparation.take(id,"other",details) && calls==9);
    preparation.beginSelected(id,user);
    preparation.finish(false);
    assert(!preparation.take(id,user,details) && calls==10);
    slow=false;
    invalid=true;
    preparation.beginSelected(id,user);
    assert(!preparation.take(id,user,details) && calls==11);
}
