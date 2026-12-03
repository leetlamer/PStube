#define PSTUBE_NATIVE_BUFFERED
#define PSTUBE_NON_SEEK
#define main mediaUnitMain
#include "media_test.cpp"
#undef main
int main(int argc,char** argv){
    assert(argc==3);
    char name[]="lean-repeat",mode[]="--2160-lean",stalls[]="--2160-stalls",recovery[]="--1440";
    for(unsigned i=0;i<3;++i){char* args[]={name,argv[1],i==1?stalls:mode};assert(mediaUnitMain(3,args)==0);assert(active==0);if(i==1)assert(hostReadStalls==2);}
    char* args[]={name,argv[2],recovery};assert(mediaUnitMain(3,args)==0);
    assert(audioInitializations==1 && active==0 && pending==0);
    puts("PASS: normal/stalled/recovered lean 4K plus 1440 recovery, one audio init, no outstanding native mock allocations");
}
