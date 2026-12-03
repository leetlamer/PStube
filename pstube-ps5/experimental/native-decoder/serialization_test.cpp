#define PSTUBE_PLAYBACK_ENTRY playbackUnitMain
#include "https_playback_test.cpp"
int main(int argc,char** argv){assert(argc==2);char serialized[]="9",control[]="7";char* args[]={argv[0],argv[1],serialized,nullptr};assert(!playbackUnitMain(3,args));args[2]=control;assert(!playbackUnitMain(3,args));assert(audioInitializations==1);puts("PASS: sample-clock and wall-clock fair-serialized full pipelines preserve packets/samples with source stalls");return 0;}
