#include "../../src/shared/app_ui.h"
#include "../../src/network_preferences.h"
#include <curl/curl.h>
#include <atomic>
#include <pthread.h>
#include <vector>
#include <cassert>
#include <unistd.h>
constexpr unsigned PS5_PAD_BUTTON_UP=0x10,PS5_PAD_BUTTON_DOWN=0x40,PS5_PAD_BUTTON_LEFT=0x80,PS5_PAD_BUTTON_RIGHT=0x20,PS5_PAD_BUTTON_L1=0x400,PS5_PAD_BUTTON_R1=0x800,PS5_PAD_BUTTON_L2=0x100,PS5_PAD_BUTTON_R2=0x200,PS5_PAD_BUTTON_CIRCLE=0x2000,PS5_PAD_BUTTON_CROSS=0x4000,PS5_PAD_BUTTON_SQUARE=0x8000,PS5_PAD_BUTTON_OPTIONS=8;
int sceKernelUsleep(unsigned us){return usleep(us);}
static console_network_settings applied{};
extern "C" void console_curl_set_network(const console_network_settings* settings){applied=*settings;}
extern "C" void console_curl_set_network_ca(const char* ca){assert(!strcmp(ca,"/app0/fixtures/pstube-ca.pem"));}
namespace pstube_native {
using Log=void(*)(const char*,...);void quiet(const char*,...){};
std::atomic<unsigned> requests{0};std::atomic<bool> testFinished{false};
bool ytFetch(const smarttube::Request&,std::string&,Log,std::atomic<bool>* cancel,size_t,curl_write_callback,void*,long timeout){assert(timeout<=5);++requests;for(unsigned i=0;i<3 && !cancel->load();++i)usleep(1000);testFinished=true;return false;}
struct NativePresenter{std::vector<uint32_t> pixels=std::vector<uint32_t>(1920*1080);unsigned frames=0;bool beginBetaUi(smarttube::Canvas& c){c.surface({pixels.data(),1920,1080,1920});return true;}bool finishBetaUi(){++frames;return true;}};
struct NativeControls{std::vector<unsigned> sequence;unsigned reads=0,at=0,initial=0;bool readMenu(uint32_t& keys){assert(++reads<1000);if(at<sequence.size())keys=sequence[at++];else if(reads==1)keys=initial;else keys=testFinished.load() && reads%3==0?PS5_PAD_BUTTON_CIRCLE:0;return true;}};
}
#include "native_network_ui.h"
int main(){using namespace pstube_native;char path[160];snprintf(path,sizeof(path),"/tmp/pstube-network-recovery-%d.json",getpid());auto cleanup=[&](){remove(path);remove((std::string(path)+".v164-backup").c_str());};cleanup();smarttube::Canvas canvas;NativePresenter presenter;
 {FILE* file=fopen(path,"wb");assert(file);fputs("{\"dns\":1,\"proxy\":0,\"port\":8080}",file);fclose(file);chmod(path,0600);probe::NetworkPreferences prefs;NativeControls controls;assert(nativeNetworkStartup(prefs,canvas,presenter,controls,quiet,path) && prefs.value.dns_mode==0 && requests==0 && applied.dns_mode==0);probe::NetworkPreferences saved;assert(saved.load(path) && saved.revision==2 && !saved.value.dns_mode);struct stat facts{};assert(!stat((std::string(path)+".v164-backup").c_str(),&facts) && (facts.st_mode&0777)==0600);}
 {probe::NetworkPreferences prefs;prefs.value.dns_mode=1;assert(prefs.save(path));NativeControls controls;testFinished=false;assert(nativeNetworkStartup(prefs,canvas,presenter,controls,quiet,path) && requests>0 && prefs.value.dns_mode==0 && applied.dns_mode==0 && presenter.frames>1);}
 {probe::NetworkPreferences prefs;prefs.value.dns_mode=1;assert(prefs.save(path));NativeControls controls;controls.initial=PS5_PAD_BUTTON_L1|PS5_PAD_BUTTON_R1;unsigned before=requests;assert(nativeNetworkStartup(prefs,canvas,presenter,controls,quiet,path) && prefs.value.dns_mode==0 && requests==before);}
 {probe::NetworkPreferences prefs;assert(prefs.save(path));NativeControls controls;controls.sequence={0,PS5_PAD_BUTTON_CROSS,0};for(int i=0;i<8;++i){controls.sequence.push_back(PS5_PAD_BUTTON_DOWN);controls.sequence.push_back(0);}controls.sequence.push_back(PS5_PAD_BUTTON_CROSS);testFinished=false;assert(nativeNetworkScreen(prefs,canvas,presenter,controls,quiet,path) && prefs.value.dns_mode==0 && applied.dns_mode==0);probe::NetworkPreferences saved;assert(saved.load(path) && saved.value.dns_mode==0);}
 cleanup();puts("PASS: legacy DNS migration/private backup, failed startup preflight recovery, emergency boot reset and failed Save leaves previous configuration active");}
