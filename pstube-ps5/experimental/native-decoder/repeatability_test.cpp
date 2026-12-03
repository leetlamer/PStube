#define PSTUBE_PLAYBACK_ENTRY playbackUnitMain
#include "https_playback_test.cpp"
int main(int argc,char** argv){assert(argc==2);char stage[]="9",noStalls[]="--no-stalls";char* args[]={argv[0],argv[1],stage,noStalls,nullptr};assert(!playbackUnitMain(4,args));assert(!playbackUnitMain(3,args));assert(!playbackUnitMain(4,args));assert(audioInitializations==1);assert(active==0);puts("PASS: normal/stalled/normal remote pipeline repeatability with one audio initialization and complete cleanup");return 0;}
