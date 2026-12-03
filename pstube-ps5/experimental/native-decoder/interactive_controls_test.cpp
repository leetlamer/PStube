#define PSTUBE_NATIVE_BUFFERED
#define PSTUBE_NON_SEEK
#define main mediaUnitMain
#include "media_test.cpp"
#undef main
struct Script {bool pausedStop=false,ran=false,resumed=false,stopped=false;};
int scriptedControl(void* context,MediaPcm& audio,Log note,uint64_t pictures){auto& s=*static_cast<Script*>(context);
 if(!s.ran && pictures>=60){s.ran=true;assert(audio.requestPause(true));uint64_t before=0,after=0,until=timer()+1000000;bool ack=false;
  while(timer()<until && !(ack=audio.pauseStatus(before)))usleep(500);assert(ack);
  usleep(s.pausedStop?1000000:8000000);assert(audio.pauseStatus(after) && after==before && !audio.unhealthy());
  note("host_pause_hold frames_unchanged=1 paused_stop=%d",s.pausedStop);
  if(s.pausedStop){s.stopped=true;return 1;}
  assert(audio.requestPause(false));s.resumed=true;
 }
 if(s.resumed && pictures>=120){s.stopped=true;return 1;}return 0;
}
int main(int argc,char** argv){assert(argc==3);char name[]="interactive",mode[]="--2160-interactive",higher[]="--1440",ultra[]="--2160-lean";
 Script first;MediaControlContext=&first;MediaControlPoll=scriptedControl;char* a[]={name,argv[1],mode};assert(mediaUnitMain(3,a)==0 && first.ran && first.resumed && first.stopped && active==0 && pending==0);
 Script second;second.pausedStop=true;MediaControlContext=&second;assert(mediaUnitMain(3,a)==0 && second.ran && second.stopped && active==0 && pending==0);
 MediaControlPoll=nullptr;MediaControlContext=nullptr;char* b[]={name,argv[2],higher};assert(mediaUnitMain(3,b)==0 && active==0);char* c[]={name,argv[1],ultra};assert(mediaUnitMain(3,c)==0 && active==0 && pending==0);
 assert(audioInitializations==1);puts("PASS: eight-second pause/resume/stop, stop while paused, full1440/4K recovery and clean resources");
}
