#include "../src/shared/core.h"
#include <atomic>
#include <curl/curl.h>
#include <cassert>
#include <chrono>
#include <cstring>
#include <thread>
namespace pstube_native {
using Log=void(*)(const char*,...);
void quiet(const char*,...){}
std::string response;
std::atomic<unsigned> fetches{0};
CURL* expectedConnection=nullptr;
CURL* audioConnection=nullptr;
bool ytFetch(const smarttube::Request& request,std::string& body,Log,std::atomic<bool>* cancelled,
             size_t limit,std::nullptr_t,std::nullptr_t,long timeout,std::nullptr_t,CURL* connection,bool playlist){
    assert(request.revalidatePlaylist);
    assert((request.url=="https://example.test/live/master" || request.url=="https://example.test/new/master") && request.httpGet && request.authorization.empty());
    assert(limit==512*1024 && timeout==2 && playlist && (connection==expectedConnection || connection==audioConnection));
    ++fetches;
    assert(!cancelled->load());
    body=response;return !body.empty();
}
}
#include "../experimental/native-decoder/live_master_refresh.h"
#include "../experimental/native-decoder/live_track_recheck.h"
namespace {
using namespace pstube_native;
std::atomic<unsigned> loads{0};
std::atomic<bool> releaseInventory{false};
bool inventoryMatches=true;
bool transientFailure=false;
CURL* expectedPlayerConnection=nullptr;
unsigned offeredHeight=1440;
unsigned inventoriesTaken=0;
void traceInventory(const char* message,...){
    if(std::strstr(message,"native_live_track_recheck current="))++inventoriesTaken;
}
LiveTrackInventory mockInventory(const smarttube::Request& request,const std::string& id,unsigned ceiling,Log,std::atomic<bool>& cancelled,CURL* playerConnection){
    assert(playerConnection==expectedPlayerConnection);
    assert(request.url=="https://example.test/player" && id=="broadcast" && (ceiling==1440 || ceiling==2160));
    ++loads;
    while(!releaseInventory.load() && !cancelled.load())std::this_thread::yield();
    return {{"https://example.test/track","host",offeredHeight==2160?3840u:2560u,offeredHeight,60,2,true},inventoryMatches,transientFailure};
}
void testInventory(){
    assert(nativeWorkerAttributes.prepare());
    smarttube::Request req;req.url="https://example.test/player";
    auto until=[](auto predicate){
        auto limit=std::chrono::steady_clock::now()+std::chrono::seconds(3);
        while(!predicate()){assert(std::chrono::steady_clock::now()<limit);std::this_thread::yield();}
    };
    for(bool lowerLimit:{false,true}){
        releaseInventory=false;
        unsigned before=loads;
        LiveTrackRecheck check(req,"broadcast",mockInventory,quiet);
        assert(!check.poll(1080,60,false,2160,2999999) && !check.poll(2160,60,true,2160,9000000));
        assert(!check.poll(1080,60,false,2160,3000000));
        until([&]{return loads==before+1;});
        assert(!check.poll(1080,60,false,2160,9000000));
        releaseInventory=true;
        if(lowerLimit){
            for(unsigned i=0;i<1000;++i){assert(!check.poll(1080,60,false,1080,10000000));std::this_thread::yield();}
        }else{
            until([&]{return check.poll(1080,60,false,2160,10000000);});
            assert(check.upgrade.quality()==1440);
        }
        assert(!check.poll(1080,60,false,lowerLimit?1080:2160,12000000) && loads==before+1);
    }
    releaseInventory=true;
    unsigned atLimit=loads;
    {
        LiveTrackRecheck check(req,"broadcast",mockInventory,quiet);
        assert(!check.poll(1440,60,true,1440,8000000) && loads==atLimit);
        assert(!check.poll(1440,60,false,1440,8000000));
        until([&]{return check.poll(1440,60,false,1440,9000000);});
        assert(check.upgrade.quality()==1440 && check.upgrade.vp9 && loads==atLimit+1);
    }
    releaseInventory=false;
    {LiveTrackRecheck check(req,"broadcast",mockInventory,quiet);check.poll(1080,60,false,2160,9000000);}
    unsigned before=loads;
    req.authorization="private";
    {LiveTrackRecheck check(req,"broadcast",mockInventory,quiet);check.poll(1080,60,false,2160,9000000);}
    assert(loads==before);
    req.authorization.clear();
    releaseInventory=true;
    {
        LiveTrackRecheck check(req,"broadcast",mockInventory,quiet);
        check.poll(1080,60,false,2160,3000000);
        until([&]{return check.poll(1080,60,false,2160,4000000);});
        assert(check.upgrade.quality()==1440);
        offeredHeight=2160;
        assert(!check.poll(1440,60,true,2160,29999999) && loads==before+1);
        until([&]{return check.poll(1440,60,true,2160,30000000);});
        assert(check.upgrade.quality()==2160);
        // Even a subsequent manual downshift cannot start a third request.
        assert(!check.poll(1440,60,true,2160,90000000) && loads==before+2);
    }
    {
        offeredHeight=1440;
        LiveTrackRecheck check(req,"broadcast",mockInventory,traceInventory);
        check.poll(1440,60,true,2160,3000000);
        until([&]{assert(!check.poll(1440,60,true,2160,4000000));return inventoriesTaken==1;});
        assert(!check.poll(1440,60,true,2160,33999999));
        offeredHeight=2160;
        until([&]{return check.poll(1440,60,true,2160,34000000);});
        assert(check.upgrade.quality()==2160);
    }
    {
        inventoryMatches=false;
        LiveTrackRecheck check(req,"broadcast",mockInventory,traceInventory);
        check.poll(1440,60,true,2160,3000000);
        until([&]{assert(!check.poll(1440,60,true,2160,4000000));return inventoriesTaken==3;});
        assert(!check.poll(1440,60,true,2160,90000000));
        assert(loads==before+5);
    }
    assert(retryLiveInventory(CURLE_SSL_CONNECT_ERROR,0,0,0,false));
    assert(!retryLiveInventory(CURLE_SSL_CONNECT_ERROR,0,0,20,false));
    assert(!retryLiveInventory(CURLE_PEER_FAILED_VERIFICATION,0,0,0,false));
    assert(!retryLiveInventory(CURLE_SSL_CONNECT_ERROR,403,0,0,false));
    assert(!retryLiveInventory(CURLE_SSL_CONNECT_ERROR,0,1,0,false));
    assert(!retryLiveInventory(CURLE_SSL_CONNECT_ERROR,0,0,0,true));
    assert(retryLiveInventory(CURLE_OUT_OF_MEMORY,0,0,1,false));
    assert(!retryLiveInventory(CURLE_OUT_OF_MEMORY,403,0,1,false));
    assert(!retryLiveInventory(CURLE_OUT_OF_MEMORY,0,1,1,false));
    assert(!retryLiveInventory(CURLE_OUT_OF_MEMORY,0,0,1,true));
    assert(!retryLiveInventory(CURLE_PEER_FAILED_VERIFICATION,0,0,1,false));
    std::shared_ptr<CURL> retained(curl_easy_init(),curl_easy_cleanup);
    expectedPlayerConnection=retained.get();assert(expectedPlayerConnection);
    for(bool recover:{true,false}){
        unsigned initial=loads,observed=inventoriesTaken;
        inventoryMatches=false;
        transientFailure=true;
        LiveTrackRecheck check(req,"broadcast",mockInventory,traceInventory,retained);
        check.poll(1080,60,false,2160,3000000);
        until([&]{assert(!check.poll(1080,60,false,2160,4000000));return inventoriesTaken==observed+1;});
        assert(!check.poll(1080,60,false,2160,8999999) && loads==initial+1);
        inventoryMatches=recover;
        transientFailure=!recover;
        bool upgraded=false;
        until([&]{upgraded=check.poll(1080,60,false,2160,9000000);return inventoriesTaken==observed+2;});
        assert(upgraded==recover && loads==initial+2);
        assert(!check.poll(1080,60,false,2160,90000000) && loads==initial+2);
    }
    expectedPlayerConnection=nullptr;
}
}
int main(){
    testInventory();
    using namespace pstube_native;
    const std::string hd="#EXTM3U\n#EXT-X-STREAM-INF:BANDWIDTH=4000000,RESOLUTION=1920x1080,FRAME-RATE=60,CODECS=\"avc1.64002A,mp4a.40.2\"\nhd.m3u8\n";
    const std::string uhd=hd+"#EXT-X-STREAM-INF:BANDWIDTH=12000000,RESOLUTION=3840x2160,FRAME-RATE=60,CODECS=\"vp09.00.51.08,opus\"\nuhd.m3u8\n";
    smarttube::Request req;req.httpGet=true;req.url="https://example.test/live/master";
    smarttube::LiveHlsVariant playing;std::string error;
    assert(smarttube::selectLiveHls(hd,req.url,2160,60,playing,error,nullptr,"original",true));
    expectedConnection=curl_easy_init();assert(expectedConnection);
    std::atomic<bool> cancelled{false};
    auto check=[&](const std::string& master,unsigned ceiling,bool expected){
        response=master;LiveMasterRefresh job;std::string out;
        job.schedule(req,quiet,12000000);assert(job.pending);
        job.fetchWhileIdle(expectedConnection,cancelled,500);
        assert(job.pending && !job.finished);
        std::thread video([&]{job.fetchWhileIdle(expectedConnection,cancelled,3200);});video.join();
        assert(!job.pending && job.finished && job.takeUpgrade(playing,ceiling,out,13000000)==expected);
        job.schedule(req,quiet,12000000);assert(!job.pending);
        assert(out==(expected?master:std::string{}));
        assert(!job.takeUpgrade(playing,ceiling,out,13000000));
    };
    check(uhd,2160,true);check(uhd,1080,false);check(hd,2160,false);check("",2160,false);
    LiveMasterRefresh growing;
    std::string upgraded;
    growing.schedule(req,quiet,11999999);assert(!growing.pending);
    response=hd;
    growing.schedule(req,quiet,12000000);
    growing.fetchWhileIdle(expectedConnection,cancelled,3200);
    growing.schedule(req,quiet,90000000);assert(!growing.pending);
    assert(!growing.takeUpgrade(playing,2160,upgraded,14000000));
    growing.schedule(req,quiet,43999999);assert(!growing.pending);
    response.clear();
    growing.schedule(req,quiet,44000000);growing.fetchWhileIdle(expectedConnection,cancelled,3200);
    assert(!growing.takeUpgrade(playing,2160,upgraded,45000000));
    growing.schedule(req,quiet,49999999);assert(!growing.pending);
    response=hd;
    growing.schedule(req,quiet,50000000);growing.fetchWhileIdle(expectedConnection,cancelled,3200);
    assert(!growing.takeUpgrade(playing,2160,upgraded,51000000));
    growing.schedule(req,quiet,110999999);assert(!growing.pending);
    response=uhd;
    growing.schedule(req,quiet,111000000);assert(growing.pending && growing.attempts==4);
    growing.fetchWhileIdle(expectedConnection,cancelled,3200);
    assert(growing.takeUpgrade(playing,2160,upgraded,112000000) && upgraded==uhd);
    int action=0;
    const std::string mid="1440p";
    for(bool failSecond:{false,true}){
        unsigned opens=0;
        assert(playLiveUpgrades(&hd,mid,action,[&](const std::string* active,std::string* next,bool restore){
            ++opens;
            if(opens==1){assert(*active==mid && next && !restore);*next=uhd;return true;}
            if(opens==2){assert(*active==uhd && !next && !restore);return !failSecond;}
            assert(opens==3 && *active==mid && !next && restore);return true;
        }));
        assert(opens==(failSecond?3u:2u));
    }
    const std::string ladder=uhd+"#EXT-X-STREAM-INF:BANDWIDTH=7000000,RESOLUTION=2560x1440,FRAME-RATE=60,CODECS=\"vp09.00.50.08,opus\"\nmid.m3u8\n";
    for(bool midFails:{false,true}){
        std::vector<unsigned> tried;
        assert(playLowerLiveHls(ladder,req.url,2160,action,[&](unsigned previous,unsigned edge,const auto& variant){
            tried.push_back(edge);
            assert(previous>edge && variant.height==edge);
            return edge==1080 || !midFails;
        }));
        assert(tried==(midFails?std::vector<unsigned>{1440,1080}:std::vector<unsigned>{1440}));
    }
    unsigned fallbackCount=0;
    assert(playLowerLiveHls(uhd,req.url,2160,action,[&](unsigned,unsigned edge,const auto&){++fallbackCount;return edge==1080;}));
    assert(fallbackCount==1);
    assert(!playLowerLiveHls(ladder,req.url,2160,action,[&](unsigned,unsigned edge,const auto&){assert(edge==1440);action=1;return false;}));
    cancelled=true;LiveMasterRefresh exiting;exiting.schedule(req,quiet,12000000);
    exiting.fetchWhileIdle(expectedConnection,cancelled,3200);
    assert(fetches==8 && !exiting.finished);
    cancelled=false;
    LiveMasterRefresh pending;
    pending.prioritizeListedQuality(1440,1080,2160);
    pending.schedule(req,quiet,1999999);assert(!pending.pending);
    pending.schedule(req,quiet,2000000);assert(pending.pending);
    pending.fetchWhileIdle(expectedConnection,cancelled,900);assert(pending.pending);
    response=hd+"#EXT-X-STREAM-INF:BANDWIDTH=7000000,RESOLUTION=2560x1440,FRAME-RATE=60,CODECS=\"vp09.00.50.08,opus\"\nmid.m3u8\n";
    pending.fetchWhileIdle(expectedConnection,cancelled,3100);
    assert(pending.takeUpgrade(playing,2160,upgraded,2400000) && upgraded==response);
    LiveMasterRefresh capped;capped.prioritizeListedQuality(1440,1080,1080);
    capped.schedule(req,quiet,2000000);assert(!capped.pending && fetches==9);
    audioConnection=curl_easy_init();assert(audioConnection);
    for(bool bothIdle:{false,true}){
        LiveMasterRefresh shared;
        shared.schedule(req,quiet,12000000);
        unsigned before=fetches;
        std::thread video([&]{shared.fetchWhileIdle(expectedConnection,cancelled,bothIdle?3100:700);});
        std::thread audio([&]{shared.fetchWhileIdle(audioConnection,cancelled,3100,"audio");});
        video.join();audio.join();
        assert(fetches==before+1 && shared.takeUpgrade(playing,2160,upgraded,14000000));
    }
    response.clear();
    LiveMasterRefresh retry;
    int64_t now=12000000;
    for(unsigned delay:{5u,15u,30u,60u,120u,120u}){
        retry.schedule(req,quiet,now);assert(retry.pending);
        retry.fetchWhileIdle(expectedConnection,cancelled,3200);
        assert(!retry.takeUpgrade(playing,2160,upgraded,now));
        now+=int64_t(delay)*1000000;
        retry.schedule(req,quiet,now-1);assert(!retry.pending);
    }
    LiveMasterRefresh listed;
    listed.prioritizeListedQuality(2160,1080,1440);
    std::string offer;
    auto refreshAt=[&](int64_t seconds,const std::string& playlist){
        response=playlist;
        listed.schedule(req,quiet,seconds*1000000);
        assert(listed.pending);
        listed.fetchWhileIdle(expectedConnection,cancelled,3200);
        return listed.takeUpgrade(playing,1440,offer,seconds*1000000);
    };
    assert(!refreshAt(2,hd) && listed.nextCheckUs==32000000);
    assert(!refreshAt(32,hd) && listed.nextCheckUs==62000000);
    assert(!refreshAt(62,"<html>Unavailable</html>") && listed.nextCheckUs==67000000);
    assert(refreshAt(67,ladder) && offer==ladder);
    smarttube::LiveHlsVariant numbered=playing;
    numbered.width=2560;numbered.height=1440;numbered.vp9=true;
    for(const auto& master:{hd,ladder}){
        LiveMasterRefresh job;
        job.schedule(req,quiet,12000000);
        response=master;
        job.fetchWhileIdle(audioConnection,cancelled,3200,"audio");
        std::string upgrade;
        assert(job.takeUpgrade(numbered,2160,upgrade,14000000)==(master==ladder));
    }
    for(bool improves:{true,false}){
        LiveMasterRefresh refresh;
        std::string replacement="https://example.test/new/master",result;
        refresh.schedule(req,quiet,12000000);
        refresh.scheduleReplacement(req,replacement,quiet,12000001);
        assert(!replacement.empty() && refresh.request.url==req.url);
        response=hd;
        refresh.fetchWhileIdle(expectedConnection,cancelled,3200);
        assert(!refresh.takeUpgrade(playing,2160,result,13000000));
        refresh.scheduleReplacement(req,replacement,quiet,13000001);
        assert(replacement.empty() && refresh.request.url=="https://example.test/new/master");
        response=improves?uhd:hd;
        refresh.fetchWhileIdle(expectedConnection,cancelled,3200);
        assert(refresh.takeUpgrade(playing,2160,result,14000000)==improves);
        if(improves){
            smarttube::LiveHlsVariant next;
            assert(smarttube::selectLiveHls(result,refresh.request.url,2160,60,next,error,nullptr,"original",true));
            assert(next.url=="https://example.test/new/uhd.m3u8");
        }else{
            refresh.schedule(req,quiet,200000000);
            assert(refresh.pending && refresh.request.url==req.url);
        }
    }
    LiveMasterRefresh plateau;
    plateau.prioritizeListedQuality(1440,1080,2160);
    for(int i=0;i<2;++i){
        auto at=int64_t(i+1)*1000000;
        std::string replacement="https://example.test/new/master",out;
        plateau.scheduleReplacement(req,replacement,quiet,at);
        response=hd;
        plateau.fetchWhileIdle(expectedConnection,cancelled,3200);
        assert(!plateau.takeUpgrade(playing,2160,out,at));
        assert(plateau.nextCheckUs==at+(i?60000000:30000000));
    }
    std::string fresh="https://example.test/new/master",result;
    plateau.scheduleReplacement(req,fresh,quiet,3000000);
    response=uhd;
    plateau.fetchWhileIdle(expectedConnection,cancelled,3200);
    assert(plateau.takeUpgrade(playing,2160,result,3000000) && result==uhd);
    curl_easy_cleanup(audioConnection);
    curl_easy_cleanup(expectedConnection);
}
