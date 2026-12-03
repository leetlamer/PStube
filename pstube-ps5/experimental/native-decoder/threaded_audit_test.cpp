#define PSTUBE_PLAYBACK_ENTRY playbackUnitMain
#include "https_playback_test.cpp"
#undef main
#define PSTUBE_HTTP_HOST
int sceNetInit();
#include "https_media.h"
int main(int argc,char** argv){assert(argc==2);zipPath=argv[1];assert(runThreadedAudit(log,timer,2));puts("PASS: threaded parser and Opus audits with stalled mocked HTTPS");return 0;}
