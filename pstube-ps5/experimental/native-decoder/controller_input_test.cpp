#define PSTUBE_NATIVE_BUFFERED
#define PSTUBE_NON_SEEK
#define main mediaUnitMain
#include "media_test.cpp"
#undef main
constexpr unsigned PS5_PAD_BUTTON_CROSS=0x4000,PS5_PAD_BUTTON_CIRCLE=0x2000,PS5_PAD_BUTTON_OPTIONS=8;
constexpr unsigned PS5_PAD_BUTTON_TRIANGLE=0x1000;
constexpr unsigned PS5_PAD_BUTTON_L2=0x100,PS5_PAD_BUTTON_R2=0x200,PS5_PAD_BUTTON_SQUARE=0x8000,PS5_PAD_BUTTON_DOWN=0x40;
constexpr unsigned PS5_PAD_BUTTON_UP=0x10;
constexpr unsigned PS5_PAD_BUTTON_LEFT=0x80,PS5_PAD_BUTTON_RIGHT=0x20;
struct PS5_PadData{uint32_t buttons=0;uint8_t connected=1;};
static uint32_t forcedButtons=0;static bool forceInput=false;
static unsigned inputStage=0,closedPads=0;static uint64_t inputPictures=0,pauseAt=0;static bool pausedStop=false;
int scePadInit(){return 0;}int scePadGetHandle(int,int,int){return 7;}int scePadOpen(int,int,int,void*){assert(false);return -1;}int scePadClose(int h){assert(h==7);++closedPads;return 0;}
int scePadReadState(int h,PS5_PadData* p){assert(h==7);*p={};p->connected=1;if(forceInput){p->buttons=forcedButtons;return 0;}
 if(inputStage==0 && inputPictures>=60){p->buttons=PS5_PAD_BUTTON_CROSS;inputStage=1;pauseAt=timer();}
 else if(inputStage==1 && timer()-pauseAt>=(pausedStop?1000000u:8000000u)){p->buttons=pausedStop?PS5_PAD_BUTTON_CIRCLE:PS5_PAD_BUTTON_CROSS;inputStage=2;}
 else if(inputStage==2){p->buttons=PS5_PAD_BUTTON_CROSS;inputStage=3;}
 else if(inputStage==3 && inputPictures>=120){p->buttons=PS5_PAD_BUTTON_CIRCLE;inputStage=4;}
 return 0;
}
#include "native_controls.h"
int actualPoll(void* context,MediaPcm& audio,Log note,uint64_t pictures){inputPictures=pictures;return NativeControls::poll(context,audio,note,pictures);}
static unsigned uiCalls=0,pausedUiCalls=0;
bool mockUi(void*,bool paused){++uiCalls;if(paused)++pausedUiCalls;return true;}
int main(int argc,char** argv){assert(argc==2);{
 NativeControls controls(log,timer);controls.setUi(mockUi,nullptr);assert(controls.open(1));char name[]="pad-input",mode[]="--2160-interactive";char* args[]={name,argv[1],mode};
 controls.begin();MediaControlContext=&controls;MediaControlPoll=actualPoll;assert(mediaUnitMain(3,args)==0 && active==0 && pending==0);
 pausedStop=true;inputStage=0;inputPictures=0;controls.begin();assert(mediaUnitMain(3,args)==0 && active==0 && pending==0);
 assert(!controls.failed && controls.pauses==2 && controls.resumes==1 && controls.stops==2 && controls.pausedStops==1);
 controls.enableSeeking();forceInput=true;forcedButtons=0;controls.begin();MediaPcm idle(log,timer);
 forcedButtons=PS5_PAD_BUTTON_RIGHT;assert(controls.update(idle,10)==2);assert(controls.update(idle,10)==0);
 forcedButtons=0;assert(controls.update(idle,10)==0);forcedButtons=PS5_PAD_BUTTON_LEFT;assert(controls.update(idle,10)==3);
 forcedButtons=0;assert(controls.update(idle,10)==0);forcedButtons=PS5_PAD_BUTTON_TRIANGLE;assert(controls.update(idle,10)==4);assert(controls.update(idle,10)==0);assert(controls.qualityChanges==1);assert(controls.forwardSeeks==1 && controls.backwardSeeks==1);
 forcedButtons=0;assert(controls.update(idle,10)==0);forcedButtons=PS5_PAD_BUTTON_R2;assert(controls.update(idle,10)==2 && NativeFastSeek);assert(controls.update(idle,10)==0);
 forcedButtons=0;controls.update(idle,10);forcedButtons=PS5_PAD_BUTTON_L2;assert(controls.update(idle,10)==3 && NativeFastSeek && controls.triggerSeeks==2);
 MediaPcm live(log,timer);live.configureSampleClock(true);assert(live.configureCapacity(8) && live.open());int16_t samples[8192*2]{};assert(live.write(samples,8192) && live.start());
 controls.setDialogs(+[](void*,bool,bool)->int{return 0;},nullptr,nullptr);forcedButtons=0;controls.begin();forcedButtons=PS5_PAD_BUTTON_R2;assert(controls.update(live,10)==0 && !controls.failed);
 controls.setDialogs(+[](void*,bool,bool)->int{NativeSeekDestination=123400000;return 2;},nullptr,nullptr);forcedButtons=0;controls.update(live,10);forcedButtons=PS5_PAD_BUTTON_RIGHT;assert(controls.update(live,10)==2 && NativeSeekDestination==123400000);assert(live.requestPause(false));
 controls.setDialogs(+[](void*,bool,bool)->int{return 0;},+[](void*,bool)->int{return 0;},&controls);
 controls.setTransport(+[](void*,int focus)->bool{assert(focus>=-1 && focus<16);return true;});
 auto press=[&](uint32_t key){forcedButtons=0;assert(controls.update(live,10)==0);forcedButtons=key;assert(controls.update(live,10)==0);};
 uint64_t accepted=0;assert(!live.pauseStatus(accepted));unsigned pausesBefore=controls.pauses;
 press(PS5_PAD_BUTTON_DOWN);assert(!live.pauseStatus(accepted) && controls.pauses==pausesBefore);
 press(PS5_PAD_BUTTON_RIGHT);press(PS5_PAD_BUTTON_LEFT);assert(!live.pauseStatus(accepted) && controls.pauses==pausesBefore);
 press(PS5_PAD_BUTTON_CIRCLE);assert(!live.pauseStatus(accepted) && controls.pauses==pausesBefore);
 // Confirming Pause must pause; the scripted second CROSS resumes the blocked loop.
 press(PS5_PAD_BUTTON_DOWN);forcedButtons=0;assert(controls.update(live,10)==0);forcedButtons=PS5_PAD_BUTTON_CROSS;
 static unsigned resumeSteps=0;hostAfterSleep=+[](unsigned us){if(us!=5000)return;if(resumeSteps++==0)forcedButtons=0;else forcedButtons=PS5_PAD_BUTTON_CROSS;};
 assert(controls.update(live,10)==0 && controls.pauses==pausesBefore+1 && !live.pauseStatus(accepted));hostAfterSleep=nullptr;
 press(PS5_PAD_BUTTON_CIRCLE);
 press(PS5_PAD_BUTTON_DOWN);press(PS5_PAD_BUTTON_DOWN);press(PS5_PAD_BUTTON_LEFT);forcedButtons=0;assert(controls.update(live,10)==0);forcedButtons=PS5_PAD_BUTTON_CROSS;assert(controls.update(live,10)==6 && NativeFeatureDestination==5 && !live.pauseStatus(accepted));
 static unsigned queued=0;NativeQueuePlaybackAction=+[](void*,unsigned action){assert(action==5);++queued;return true;};forcedButtons=0;controls.begin();press(PS5_PAD_BUTTON_DOWN);press(PS5_PAD_BUTTON_DOWN);press(PS5_PAD_BUTTON_LEFT);forcedButtons=0;assert(controls.update(live,10)==0);forcedButtons=PS5_PAD_BUTTON_CROSS;assert(controls.update(live,10)==0 && queued==1 && !live.pauseStatus(accepted));NativeQueuePlaybackAction=nullptr;press(PS5_PAD_BUTTON_CIRCLE);
 controls.begin();press(PS5_PAD_BUTTON_DOWN);press(PS5_PAD_BUTTON_DOWN);press(PS5_PAD_BUTTON_LEFT);press(PS5_PAD_BUTTON_LEFT);assert(!live.pauseStatus(accepted));NativeHdrEnabled=true;forcedButtons=0;assert(controls.update(live,10)==0);forcedButtons=PS5_PAD_BUTTON_CROSS;assert(controls.update(live,10)==4 && !NativeHdrEnabled && NativeHdrChanged);press(PS5_PAD_BUTTON_LEFT);NativeEndMode=0;press(PS5_PAD_BUTTON_CROSS);assert(NativeEndMode==1 && !live.pauseStatus(accepted));press(PS5_PAD_BUTTON_CROSS);assert(NativeEndMode==2);press(PS5_PAD_BUTTON_CROSS);assert(NativeEndMode==0);press(PS5_PAD_BUTTON_CIRCLE);
 controls.setAutomatic(+[](void*)->int{NativeSeekDestination=21000000;return 2;});forcedButtons=0;assert(controls.update(live,10)==2 && NativeSeekDestination==21000000);controls.setAutomatic(nullptr);
 controls.setDialogs(nullptr,nullptr,nullptr);assert(live.finish(false));forceInput=false;
 controls.report();MediaControlPoll=nullptr;MediaControlContext=nullptr;
 }assert(closedPads==1 && uiCalls>=5 && pausedUiCalls>=2);puts("PASS: actual controller handler edge debounce, 8second pause/resume/stop, stop while paused and close");
}
