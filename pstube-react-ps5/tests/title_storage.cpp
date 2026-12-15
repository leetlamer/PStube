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
    probe::NetworkPreferences net;
    assert(net.save(PSTUBE_SETTINGS "/network") && net.load(PSTUBE_SETTINGS "/network"));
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
    fs::remove_all(PSTUBE_CACHE);
    fs::create_directory_symlink("..",PSTUBE_CACHE);
    assert(!appStorage::prepare());
    nativeWriteMetadata(video);
    assert(!fs::exists(nativeMetadataPath(video.id,".")));
    fs::remove(PSTUBE_CACHE);
    assert(appStorage::prepare() && mode(PSTUBE_CACHE)==0777);
    umask(mask);
    fs::current_path(before);
    fs::remove_all(path);
    puts("PASS: title-only storage, permission repair, two caches, settings, private account files and link rejection");
}
