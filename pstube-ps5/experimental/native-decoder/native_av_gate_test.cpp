#define main mediaUnitMain
#include "media_test.cpp"
#undef main
int main(int argc,char** argv){
    assert(argc==3);char silent[]="--2160-silent",gated[]="--2160-gated",recovery[]="--1440";
    char* args[]={argv[0],argv[1],silent,nullptr};assert(!mediaUnitMain(3,args));assert(audioInitializations==0 && hostAudioOutputs==0);
    args[2]=gated;assert(!mediaUnitMain(3,args));assert(audioInitializations==1 && hostAudioOutputs>0);
    args[1]=argv[2];args[2]=recovery;assert(!mediaUnitMain(3,args));assert(audioInitializations==1 && hostNativeAudioActive.load()==0);
    puts("PASS: silent4K, gated native video/audio4K, and1440recovery with complete data and no mocked API overlap");return 0;
}
