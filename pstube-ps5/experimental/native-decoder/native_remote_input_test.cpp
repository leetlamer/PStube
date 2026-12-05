#include <initializer_list>

#include <cstdint>
#include <cassert>
#include <cstdio>
#define PS5_PAD_PORT_TYPE_REMOTE_CONTROL 16
#define PS5_USER_ID_SYSTEM 255
constexpr uint32_t PS5_PAD_BUTTON_UP=0x10,PS5_PAD_BUTTON_DOWN=0x40,PS5_PAD_BUTTON_LEFT=0x80,PS5_PAD_BUTTON_RIGHT=0x20,PS5_PAD_BUTTON_CROSS=0x4000,PS5_PAD_BUTTON_CIRCLE=0x2000,PS5_PAD_BUTTON_OPTIONS=8,PS5_PAD_BUTTON_SQUARE=0x8000,PS5_PAD_BUTTON_L2=0x100,PS5_PAD_BUTTON_R2=0x200;
struct PS5_PadData{uint32_t buttons=0;uint8_t unknown[15]{},connected=1;};
static PS5_PadData input;static int opened=0,closed=0;static bool unavailable=false;
int scePadGetHandle(int user,int port,int index){assert(user==255 && port==16 && !index);return -1;}
int scePadOpen(int user,int port,int index,void*){assert(user==255 && port==16 && !index);++opened;return unavailable?-1:9;}
int scePadReadState(int handle,PS5_PadData* out){assert(handle==9);*out=input;return 0;}
int scePadClose(int handle){assert(handle==9);++closed;return 0;}
namespace pstube_native{using Log=void(*)(const char*,...);void quiet(const char*,...){};}
#include "native_remote_input.h"
int main(){using namespace pstube_native;NativeRemoteInput remote;remote.open(quiet);assert(remote.available());input.buttons=PS5_PAD_BUTTON_UP|PS5_PAD_BUTTON_DOWN|PS5_PAD_BUTTON_RIGHT;assert(remote.read(quiet)==input.buttons);input.buttons=PS5_PAD_BUTTON_LEFT;assert(remote.read(quiet)==PS5_PAD_BUTTON_LEFT && remote.connected);input.buttons=PS5_PAD_BUTTON_OPTIONS;assert(remote.read(quiet)==PS5_PAD_BUTTON_SQUARE);input.buttons=0;
for(auto code:{13u,15u,18u,23u,24u,25u,45u,22u,26u}){input.unknown[3]=code;remote.read(quiet);assert(remote.mediaCode==code);remote.read(quiet);assert(remote.mediaCode==0);input.unknown[3]=0;remote.read(quiet);}
input.connected=0;input.buttons=PS5_PAD_BUTTON_CROSS;assert(remote.read(quiet)==0 && !remote.connected && !remote.mediaCode);remote.close();assert(opened==1 && closed==1);unavailable=true;remote.open(quiet);assert(!remote.available() && !remote.read(quiet));remote.close();assert(closed==1);puts("PASS: optional system remote port, navigation, menu mapping, media key edges, disconnect releases and ownership");}
