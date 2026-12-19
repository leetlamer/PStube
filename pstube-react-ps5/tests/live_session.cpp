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
    reply=R"({"token_type":"Bearer","access_token":"fresh","expires_in":3600})";
    assert(account.authorizePlayback(bearer,true) && bearer=="fresh" && renewals==3);
    assert(account.authorizePlayback(bearer) && bearer=="fresh" && renewals==3);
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
    account.oauth.refreshToken="other";
    assert(account.slots.remember(account.oauth,true));
    auto failedAdd=account.oauth;failedAdd.refreshToken="unsaved";
    auto blockedIndex=std::string(path)+"/account.accounts.json.part";
    assert(std::filesystem::create_directory(blockedIndex));
    const unsigned before=account.slots.active;
    assert(!account.slots.remember(failedAdd,true) && account.slots.active==before && account.slots.slots.size()==2);
    assert(!std::filesystem::exists(std::string(path)+"/account.slot3"));
    assert(std::filesystem::remove(blockedIndex));
    const auto otherHistory=account.slots.searchHistoryPath();
    std::ofstream(otherHistory)<<"other history";
    assert(account.slots.guest(account.oauth) && account.slots.cycle(account.oauth));
    assert(account.slots.setDefault());
    reply=R"({"token_type":"Bearer","access_token":"memory-only","refresh_token":"rotated","expires_in":3600})";
    assert(account.authorizePlayback(bearer) && bearer=="memory-only");
    smarttube::OAuth restored;
    assert(account.slots.restore(restored) && restored.refreshToken=="rotated" && restored.accessToken.empty());
    account.oauth.expiresAt=0;
    reply=R"({"error":"invalid_grant"})";
    assert(!account.authorizePlayback(bearer) && bearer.empty() && account.oauth.status.find("Sign out")!=std::string::npos);
    assert(account.signOut() && !std::filesystem::exists(signedHistory));
    assert(account.slots.restore(restored) && !restored.linked() && account.slots.slots.size()==1);
    assert(std::filesystem::exists(otherHistory) && account.slots.cycle(restored) && restored.refreshToken=="other");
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
    job.finish();
    unsigned applied=0;
    auto getRatings=[](smarttube::Video& video,Log,std::atomic<bool>* cancel){
        assert(!cancel->load() && video.id=="abcdefghijk");
        video.dislikes="~21";
        return true;
    };
    auto apply=[&](const auto& counts){assert(counts.dislikes=="~21");++applied;};
    job.poll("",show,"abcdefghijk",getRatings,apply);
    until([&]{job.poll("",show,"abcdefghijk",getRatings,apply);return applied==1;});
    job.finish();
    releasePhoto=false;
    job.poll(photo,show,"abcdefghijk",getRatings,apply);
    until([&]{return fetches==3;});
    job.finish();
    assert(applied==1 && shown==1);
    releasePhoto=true;
    job.poll(photo,show,"abcdefghijk",getRatings,apply);
    until([&]{job.poll(photo,show,"abcdefghijk",getRatings,apply);return applied==2;});
    assert(shown==2);
    job.finish();
    puts("PASS: optional ratings without artwork, combined fetch and cancellation");
    puts("PASS: playback account refresh, explicit guest selection, deferred artwork, cancellation and one publication");
}
