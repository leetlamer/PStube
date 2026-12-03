#define PSTUBE_PLAYBACK_ENTRY playbackUnitMain
#include "https_playback_test.cpp"
#undef main
int main(int argc,char** argv){assert(argc==2);char one[]="1",zero[]="0",three[]="4";char* args[]={argv[0],argv[1],three,nullptr};assert(!playbackUnitMain(3,args));assert(audioInitializations==1);args[2]=one;assert(!playbackUnitMain(3,args));args[2]=zero;assert(!playbackUnitMain(3,args));assert(audioInitializations==1);puts("PASS: sequential audio-only/full playback initializes audio exactly once");return 0;}
