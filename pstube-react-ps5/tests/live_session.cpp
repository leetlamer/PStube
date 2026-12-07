#include "../src/shared/app_ui.h"
#include "../src/player_features.h"
#include <atomic>
#include <cassert>
#include <chrono>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <thread>

namespace probe {struct Document {std::string body,error;};}
#include "../src/beta_account.h"

namespace pstube_native {
using Log=void(*)(const char*,...);
void quiet(const char*,...){}
std::atomic<unsigned> fetches{0};
std::atomic<bool> releasePhoto{false};
bool ytFetch(const smarttube::Request& photo,std::string& bytes,Log,std::atomic<bool>* cancel,size_t limit,
             std::nullptr_t,std::nullptr_t,long timeout){
    assert(photo.httpGet && photo.authorization.empty() && photo.accept=="image/jpeg" && limit==524288 && timeout==3);
    assert(photo.url=="https://yt3.ggpht.com/test=s128-c-rj");
    ++fetches;
    while(!releasePhoto && !cancel->load())std::this_thread::yield();
    if(cancel->load())return false;
    bytes="picture";
    return true;
}
}
#include "../experimental/native-decoder/live_channel_artwork.h"

template<class Ready> void until(Ready ready){
    auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(3);
    while(!ready()){
        assert(std::chrono::steady_clock::now()<deadline);
        std::this_thread::yield();
    }
}
int main(){
    std::string reply;
    unsigned renewals=0;
    probe::BetaAccount account([&](const smarttube::Request&,size_t){
        ++renewals;
        return probe::Document{reply,{}};
    },false);
    char path[]="/tmp/pstube-session-XXXXXX";
    assert(mkdtemp(path));
    account.slots.init(std::string(path)+"/account",account.oauth);
    std::string bearer="previous user";
    assert(account.authorizePlayback(bearer) && bearer.empty() && !renewals);
    account.oauth.accessToken="first";account.oauth.refreshToken="saved";account.oauth.expiresAt=time(nullptr)+600;
    assert(account.authorizePlayback(bearer) && bearer=="first" && !renewals);
    account.oauth.expiresAt=0;
    reply=R"({"error":"temporarily_unavailable"})";
    assert(!account.authorizePlayback(bearer) && bearer.empty() && renewals==1 && account.oauth.linked());
    reply=R"({"token_type":"Bearer","access_token":"renewed","expires_in":3600})";
    assert(account.authorizePlayback(bearer) && bearer=="renewed" && renewals==2);
    assert(account.authorizePlayback(bearer) && bearer=="renewed" && renewals==2);
    account.oauth.clear();
    assert(account.authorizePlayback(bearer) && bearer.empty());
    assert(account.slots.guest(account.oauth));
    const auto guestHistory=account.slots.searchHistoryPath();
    std::ofstream(guestHistory)<<"[\"guest search\"]";
    account.oauth.refreshToken="saved";
    assert(account.slots.remember(account.oauth,true));
    const auto signedHistory=account.slots.searchHistoryPath();
    assert(signedHistory!=guestHistory);
    std::ofstream(signedHistory)<<"[\"profile search\"]";
    assert(account.slots.guest(account.oauth) && account.slots.searchHistoryPath()==guestHistory);
    assert(account.slots.cycle(account.oauth) && account.slots.searchHistoryPath()==signedHistory);
    assert(account.slots.forget(account.oauth) && !std::filesystem::exists(signedHistory));
    assert(std::filesystem::exists(guestHistory));
    std::filesystem::remove_all(path);

    using namespace pstube_native;
    assert(nativeWorkerAttributes.prepare());
    const std::string photo="https://yt3.ggpht.com/test=s64";
    assert(channelArtworkUrl("https://unknown.test/icon").empty());
    assert(channelArtworkUrl(photo)=="https://yt3.ggpht.com/test=s128-c-rj");
    assert(channelArtworkUrl("https://yt3.ggpht.com/test?x=1")=="https://yt3.ggpht.com/test?x=1");
    LiveChannelArtwork job(quiet);
    unsigned shown=0;
    auto show=[&](const auto& url,const auto& bytes,bool cached){
        assert(bytes=="picture" && url==channelArtworkUrl(photo) && !cached);++shown;
    };
    assert(!fetches);
    job.poll(photo,show);
    until([&]{return fetches==1;});
    for(unsigned i=0;i<40;++i)job.poll(photo,show);
    assert(!shown && fetches==1);
    job.finish();
    releasePhoto=true;
    job.poll(photo,show);
    until([&]{job.poll(photo,show);return shown==1;});
    job.poll(photo,show);
    assert(fetches==2 && shown==1);
    puts("PASS: playback account refresh, explicit guest selection, deferred artwork, cancellation and one publication");
}
