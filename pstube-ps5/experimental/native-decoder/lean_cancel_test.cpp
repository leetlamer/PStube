#define PSTUBE_NATIVE_BUFFERED
#define PSTUBE_NON_SEEK
#define main mediaUnitMain
#include "media_test.cpp"
#undef main
int main(int argc,char** argv){assert(argc==3);
 char name[]="cancel-switch",cancel[]="--2160-cancel",higher[]="--1440",ultra[]="--2160-lean";
 char* first[]={name,argv[1],cancel};assert(mediaUnitMain(3,first)==0 && active==0 && hostAudioOutputs>0);assert(pending==0); // mock decoder delete discards its delayed pictures
 char* second[]={name,argv[2],higher};assert(mediaUnitMain(3,second)==0 && active==0);
 char* third[]={name,argv[1],ultra};assert(mediaUnitMain(3,third)==0 && active==0 && pending==0);
 assert(audioInitializations==1);puts("PASS: cancel4K180, 1440 recovery, full4K recovery, clean native mock allocations and one audio init");
}
