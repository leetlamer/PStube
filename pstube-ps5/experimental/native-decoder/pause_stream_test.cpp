#define PSTUBE_NATIVE_BUFFERED
#define PSTUBE_NON_SEEK
#define main mediaUnitMain
#include "media_test.cpp"
#undef main
int main(int argc,char** argv){assert(argc==3);
 char name[]="pause-stream",mode[]="--2160-pause",higher[]="--1440";
 char* first[]={name,argv[1],mode};assert(mediaUnitMain(3,first)==0 && active==0 && pending==0);
 char* second[]={name,argv[2],higher};assert(mediaUnitMain(3,second)==0 && active==0 && pending==0);
 assert(audioInitializations==1);puts("PASS: 4K pause-resume720frames then1440recovery, one audio init, clean native mock allocations");
}
