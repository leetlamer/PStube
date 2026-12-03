#define PSTUBE_NATIVE_BUFFERED
#define PSTUBE_NON_SEEK
#define main mediaUnitMain
#include "media_test.cpp"
#undef main
int main(int argc,char** argv){
    assert(argc==3);
    char name[]="lean-repeat",mode[]="--2160-lean",recovery[]="--1440";
    for(unsigned i=0;i<3;++i){char* args[]={name,argv[1],mode};assert(mediaUnitMain(3,args)==0);assert(active==0);}
    char* args[]={name,argv[2],recovery};assert(mediaUnitMain(3,args)==0);
    assert(audioInitializations==1 && active==0 && pending==0);
    puts("PASS: three sequential strict lean 4K sessions plus 1440 recovery, one audio init, no outstanding native mock allocations");
}
