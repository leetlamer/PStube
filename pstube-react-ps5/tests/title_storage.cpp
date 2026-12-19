#include "../src/shared/app_storage.h"
#include "../src/shared/account_slots.h"
#include "../src/shared/app_state.h"
#include "../src/network_preferences.h"
#include "../experimental/native-decoder/native_metadata_cache.h"
#include <cassert>
#include <filesystem>
#include <fstream>

int main(){
    using namespace pstube_native;
    using namespace smarttube;
    namespace fs=std::filesystem;
    char path[]="/private/tmp/pstube-storage-XXXXXX";
    assert(mkdtemp(path));
    auto before=fs::current_path();
    fs::current_path(path);
    fs::create_directory_symlink(".",PSTUBE_ROOT);
    assert(!appStorage::prepare() && !fs::exists("settings"));
    fs::remove(PSTUBE_ROOT);
    auto mask=umask(0077);
    // A fresh PKG install and an existing folder install share one location.
    assert(appStorage::prepare());
    struct stat root{};
    assert(lstat(PSTUBE_ROOT,&root)==0 && (root.st_mode&07777)==0777);
    assert(std::distance(fs::directory_iterator("."),fs::directory_iterator{})==1);
    assert(chmod(PSTUBE_ROOT,0700)==0);
    assert(appStorage::prepare());
    assert(chmod(PSTUBE_CACHE,0700)==0 && appStorage::prepare());
    auto mode=[](const char* name){
        struct stat info{};
        assert(lstat(name,&info)==0);
        return info.st_mode&07777;
    };
    assert(mode(PSTUBE_ROOT)==0700);
    for(auto dir:{PSTUBE_SETTINGS,PSTUBE_CACHE,PSTUBE_LOGS})assert(mode(dir)==0777);
    Library library;
    library.preferences.height=1080;
    assert(library.save(PSTUBE_SETTINGS "/library"));
    Library restored;
    assert(restored.load(PSTUBE_SETTINGS "/library") && restored.preferences.height==1080);
    const char* oversized=PSTUBE_SETTINGS "/oversized";
    std::ofstream(oversized)<<"{}"<<std::string(128*1024-2,' ')<<"x";
    assert(!restored.load(oversized) && restored.preferences.height==1080);
    std::string config=R"({"client_id":"valid.apps.googleusercontent.com","client_secret":"test"})";
    config.resize(16384,' ');
    std::ofstream(oversized)<<config<<"x";
    OAuth bounded;
    assert(!bounded.loadConfig(oversized) && bounded.clientId.empty());
    std::ofstream(oversized)<<config;
    assert(bounded.loadConfig(oversized));
    fs::remove(oversized);
    probe::NetworkPreferences net;
    assert(net.save(PSTUBE_SETTINGS "/network") && net.load(PSTUBE_SETTINGS "/network"));
    for(int mode=0;mode<playbackNetwork::Count;++mode){
        net.engine=mode;
        assert(net.save(PSTUBE_SETTINGS "/network"));
        probe::NetworkPreferences recovered;
        assert(recovered.load(PSTUBE_SETTINGS "/network") && recovered.engine==mode);
    }
    for(const char* legacy:{R"({"dns":0,"proxy":0,"port":8080})",R"({"dns":0,"proxy":0,"port":8080,"playbackEngine":99})"}){
        std::ofstream(PSTUBE_SETTINGS "/network")<<legacy;
        assert(net.load(PSTUBE_SETTINGS "/network") && net.engine==playbackNetwork::Standard);
    }
    OAuth auth;
    auth.clientId="fixture";auth.refreshToken="local-only";
    AccountSlots slots;
    slots.init(PSTUBE_SETTINGS "/account",auth);
    assert(slots.remember(auth,true) && mode(PSTUBE_SETTINGS "/account.slot1")==0600);
    Keyboard keyboard;
    keyboard.value="search";
    assert(keyboard.remember(slots.searchHistoryPath()));
    assert(slots.forget(auth));
    Video video{"abcdefghijk","example","channel",""};
    nativeWriteMetadata(video);
    Video loaded;
    assert(nativeReadMetadata(video.id,loaded) && loaded.title==video.title);
    char image[4]={char(255),char(216),1,2},bytes[4]{};
    nativeWriteIcon("example",image,sizeof(image));
    assert(nativeReadIcon("example",bytes,sizeof(bytes))==4 && !memcmp(bytes,image,4));
    assert(!appStorage::writeFile("elsewhere") && !appStorage::writeFile(PSTUBE_LOGS "/../bad"));
    std::ofstream("sentinel")<<"untouched";
    fs::create_symlink("../../sentinel",PSTUBE_SETTINGS "/library.part");
    assert(library.save(PSTUBE_SETTINGS "/library") && fs::file_size("sentinel")==9);
    const char* current=PSTUBE_LOGS "/current.log";
    const char* previous=PSTUBE_LOGS "/previous.log";
    for(int session=1;session<=3;++session){
        auto log=appStorage::startLog(current,previous);
        assert(log && fprintf(log,"%d",session)==1 && fclose(log)==0 && mode(current)==0600);
        if(session==1)assert(!fs::exists(previous));
        else{
            int old=0;
            assert((std::ifstream(previous)>>old) && old==session-1 && mode(previous)==0600);
        }
    }
    fs::create_directory(PSTUBE_LOGS "/blocked");
    assert(!appStorage::startLog(current,PSTUBE_LOGS "/blocked") && fs::file_size(current)==1);
    fs::remove(current);
    fs::create_symlink("../../sentinel",current);
    assert(!appStorage::startLog(current,previous) && fs::file_size("sentinel")==9);
    auto proceed=[](unsigned,unsigned){return true;};
    auto icon=nativeIconPath(nativeIconKey("example"));
    auto metadata=nativeMetadataPath(video.id,PSTUBE_CACHE);
    std::ofstream(icon+".tmp")<<"leftover";
    std::ofstream(metadata+".tmp")<<"leftover";
    for(auto name:{"icon-128.jpgcache","metadata-256.json","unrelated"})
        std::ofstream(fs::path(PSTUBE_CACHE)/name)<<"keep";
    auth.clientId="fixture";auth.refreshToken="local-only";
    assert(slots.remember(auth,true));
    auto cancelled=clearCacheSlots(CacheKind::Images,[](unsigned,unsigned){return false;});
    assert(cancelled.cancelled && !cancelled.removed && fs::exists(icon));
    auto images=clearCacheSlots(CacheKind::Images,proceed);
    assert(images.missing==254 && !images.firstError);
    assert(!images.failed && images.removed==2 && images.bytes==28 && !fs::exists(icon+".tmp"));
    assert(!nativeReadIcon("example",bytes,4) && nativeReadMetadata(video.id,loaded));
    assert(!clearCacheSlots(CacheKind::Images,proceed).removed);
    nativeWriteIcon("example",image,sizeof(image));
    auto details=clearCacheSlots(CacheKind::Metadata,proceed);
    assert(details.missing==510 && !details.firstError);
    assert(!details.failed && details.removed==2 && !fs::exists(metadata+".tmp"));
    assert(!nativeReadMetadata(video.id,loaded) && nativeReadIcon("example",bytes,4)==4);
    assert(restored.load(PSTUBE_SETTINGS "/library") && net.load(PSTUBE_SETTINGS "/network"));
    assert(mode(PSTUBE_SETTINGS "/account.slot1")==0600 && fs::file_size(previous)==1);
    for(auto name:{"icon-128.jpgcache","metadata-256.json","unrelated"})
        assert(fs::file_size(fs::path(PSTUBE_CACHE)/name)==4);
    assert(imageReads.largest==4 && metadataReads.largest>0);
    assert(!imageReads.invalid && !metadataReads.invalid);
    fs::resize_file(icon,18);
    assert(!nativeReadIcon("example",bytes,4) && imageReads.invalid==1);
    nativeWriteIcon("example",image,4);
    std::fstream(icon,std::ios::in|std::ios::out|std::ios::binary).seekp(16).put('x');
    assert(!nativeReadIcon("example",bytes,4) && imageReads.invalid==2);
    std::ofstream(metadata)<<"{";
    assert(!nativeReadMetadata(video.id,loaded) && metadataReads.invalid==1);
    std::ofstream(metadata)<<std::string(metadataLimit+1,'x');
    assert(!nativeReadMetadata(video.id,loaded) && metadataReads.invalid==2);
    nativeWriteMetadata(video);
    assert(nativeReadMetadata(video.id,loaded));
    fs::remove(metadata);
    fs::create_symlink("../../sentinel",metadata);
    auto linked=clearCacheSlots(CacheKind::Metadata,proceed);
    assert(linked.failed==1 && linked.firstError && !strcmp(linked.stage,"open_or_stat"));
    assert(fs::is_symlink(metadata) && fs::file_size("sentinel")==9);
    fs::remove_all(PSTUBE_CACHE);
    fs::create_directory_symlink("..",PSTUBE_CACHE);
    assert(!appStorage::prepare());
    assert(clearCacheSlots(CacheKind::Images,proceed).failed==1);
    nativeWriteMetadata(video);
    assert(!fs::exists(nativeMetadataPath(video.id,".")));
    fs::remove(PSTUBE_CACHE);
    assert(appStorage::prepare() && mode(PSTUBE_CACHE)==0777);
    umask(mask);
    fs::current_path(before);
    fs::remove_all(path);
    puts("PASS: title-only storage, permission repair, selective cleanup, malformed cache rejection, settings, private account files and link rejection");
}
