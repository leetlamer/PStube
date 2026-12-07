// PStube data-only decoder probe. This is not a registered-title installer.
#include "decoder_session.h"
#include "../../src/ivf.h"
#include <dlfcn.h>
#include <stdio.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <errno.h>
#include <time.h>
#ifdef PSTUBE_NATIVE_PRESENT
#include "native_presenter.h"
#ifdef PSTUBE_NATIVE_MEDIA
#include "compressed_media.h"
#ifdef PSTUBE_NATIVE_BUFFERED
#include "buffered_media.h"
#ifdef PSTUBE_NATIVE_HTTP
#include "http_media.h"
#ifdef PSTUBE_NATIVE_HTTPS
#include "https_media.h"
#ifdef PSTUBE_NATIVE_POOL_PROBE
#include "local_pool_probe.h"
#include "player_menu.h"
#include "captured_replay.h"
#ifdef PSTUBE_NATIVE_BETA_UI
#include "native_beta_ui.h"
#endif
#endif
#endif
#endif
#endif
#endif
#endif
#ifdef PSTUBE_REGISTERED_TITLE
extern "C" int sceKernelDebugOutText(int,const char*);
#endif
namespace {
FILE* logFile=nullptr;uint64_t noteEpoch=0;
uint64_t microseconds();
void note(const char* format,...) {
    char line[1024];va_list args;va_start(args,format);vsnprintf(line,sizeof(line),format,args);va_end(args);
    #ifdef PSTUBE_REGISTERED_TITLE
    sceKernelDebugOutText(0,line);
#endif
    uint64_t now=microseconds(),elapsed=noteEpoch && now>=noteEpoch?now-noteEpoch:0;
    printf("[PStubeNative] elapsed_us=%llu %s\n",(unsigned long long)elapsed,line);fflush(stdout);
    if(logFile) {fprintf(logFile,"[PStubeNative] elapsed_us=%llu %s\n",(unsigned long long)elapsed,line);fflush(logFile);}
}
#ifdef PSTUBE_REGISTERED_TITLE
extern "C" {
int64_t sceKernelGetDirectMemorySize();
int sceKernelAllocateDirectMemory(int64_t,int64_t,size_t,size_t,int,int64_t*);
int sceKernelMapDirectMemory(void**,size_t,int,int,int64_t,size_t);
int sceKernelReleaseDirectMemory(int64_t,size_t);
int sceKernelMunmap(void*,size_t);
int sceKernelMapNamedFlexibleMemory(void**,size_t,int,int,const char*);
int sceKernelReleaseFlexibleMemory(void*,size_t);
int sceSysmoduleLoadModule(uint16_t);
int sceSystemServiceLoadExec(const char*,const char**);
int sceKernelUsleep(unsigned);
int sceUserServiceInitialize(void*);
int sceUserServiceGetInitialUser(int*);
}
bool bindApi(pstube_native::DecoderApi& api) {
    // Public native backend loads sysmodule 207 before using Videodec2.
    int rc=sceSysmoduleLoadModule(207);
    note("load_videodec2 sysmodule=207 rc=0x%08x",static_cast<unsigned>(rc));
    api.queryCompute=&sceVideodec2QueryComputeMemoryInfo;
    api.allocateQueue=&sceVideodec2AllocateComputeQueue;
    api.releaseQueue=&sceVideodec2ReleaseComputeQueue;
    api.queryDecoder=&sceVideodec2QueryDecoderMemoryInfo;
    api.createDecoder=&sceVideodec2CreateDecoder;
    api.deleteDecoder=&sceVideodec2DeleteDecoder;
    api.reset=&sceVideodec2Reset;
    api.decode=&sceVideodec2Decode;
    api.flush=&sceVideodec2Flush;
    api.directLimit=&sceKernelGetDirectMemorySize;
    api.allocateDirect=&sceKernelAllocateDirectMemory;
    api.mapDirect=&sceKernelMapDirectMemory;
    api.releaseDirect=&sceKernelReleaseDirectMemory;
    api.unmap=&sceKernelMunmap;
    api.mapFlexible=&sceKernelMapNamedFlexibleMemory;
    api.releaseFlexible=&sceKernelReleaseFlexibleMemory;
    bool complete=api.complete();note("decoder_api_complete=%d",complete);return complete;
}
uint64_t microseconds() {
    timespec t{};if(clock_gettime(CLOCK_MONOTONIC,&t)) return 0;
    return uint64_t(t.tv_sec)*1000000+uint64_t(t.tv_nsec)/1000;
}
void timingNote(const char* format,...) {
    // Avoid synchronous file/kernel logging on each timed frame.
    if(!strncmp(format,"enter Decode",12) || !strncmp(format,"enter Flush",11) ||
       !strncmp(format,"hardware_picture_validated",26)) return;
    va_list args;va_start(args,format);char line[1024];vsnprintf(line,sizeof(line),format,args);va_end(args);
    if((!strncmp(line,"decode rc=",10) && strstr(line,"rc=0x00000000") && strstr(line,"error=0")) ||
       !strncmp(line,"flush rc=0x00000000",19) ||
       !strncmp(line,"picture valid=1 error=0",22)) return;
    note("%s",line);
}
[[maybe_unused]] bool fixture(pstube_native::DecoderApi& api,const char* file,unsigned width,unsigned height,bool avc,bool sustained=false,unsigned pass=0
#ifdef PSTUBE_NATIVE_PRESENT
    ,pstube_native::NativePresenter* presenter=nullptr
#endif
    ) {
    char path[256];snprintf(path,sizeof(path),"/app0/fixtures/%s",file);
    FILE* source=fopen(path,"rb");if(!source) {note("fixture_missing=%s",file);return false;}
    // Read bounded access units instead of allocating the complete 4K fixture.
    size_t capacity=avc?256u*1024:4u*1024*1024;
    auto* bytes=static_cast<uint8_t*>(malloc(capacity));
    if(!bytes) {note("fixture_allocation_failed bytes=%llu errno=%d",(unsigned long long)capacity,errno);fclose(source);return false;}
    size_t length=0;unsigned expectedPackets=1;
    if(avc) {
        length=fread(bytes,1,capacity,source);
        if(!length || !feof(source)) {note("avc_fixture_read_failed bytes=%llu errno=%d",(unsigned long long)length,errno);free(bytes);fclose(source);return false;}
    } else {
        uint8_t header[32]{};
        if(fread(header,1,sizeof(header),source)!=sizeof(header) || memcmp(header,"DKIF",4) ||
           probe::little16(header+4)!=0 || probe::little16(header+6)!=32 || memcmp(header+8,"VP90",4) ||
           probe::little16(header+12)!=width || probe::little16(header+14)!=height) {
            note("ivf_header_invalid source=%s",file);free(bytes);fclose(source);return false;
        }
        expectedPackets=probe::little32(header+24);
        if(!expectedPackets || expectedPackets>240) {note("ivf_packet_count_invalid count=%u",expectedPackets);free(bytes);fclose(source);return false;}
    }
    bool ok=true,got=false,any=false;
    {
        pstube_native::DecoderSession session(api,sustained?timingNote:note,sustained?microseconds:nullptr);
#ifdef PSTUBE_NATIVE_PRESENT
        if(presenter) {presenter->resetMetrics();session.setConsumer(pstube_native::NativePresenter::consume,presenter);}
#endif
        note("fixture_begin codec=%s size=%ux%u source=%s",avc?"AVC":"VP9",width,height,file);
        ok=session.open(width,height,avc);
        uint64_t begin=microseconds();unsigned packets=0;
        if(ok && avc) {ok=session.submit(bytes,static_cast<size_t>(length),0,got);any=got;}
        else if(ok) {
            unsigned sequence=0;
            while(ok && packets<expectedPackets && (sustained || (sequence<8 && !any))) {
                uint8_t packetHeader[12]{};
                size_t read=fread(packetHeader,1,sizeof(packetHeader),source);
                if(!read && feof(source)) break;
                size_t packetSize=probe::little32(packetHeader);
                if(read!=sizeof(packetHeader) || !packetSize || packetSize>capacity || fread(bytes,1,packetSize,source)!=packetSize) {
                    note("ivf_packet_read_failed sequence=%u bytes=%llu errno=%d",sequence,(unsigned long long)packetSize,errno);ok=false;break;
                }
                ++packets;const uint8_t* packet=bytes;
                pstube_native::AccessUnit units[8]{};unsigned count=0;
                ok=pstube_native::splitVp9(packet,packetSize,units,count);
                for(unsigned i=0;ok && i<count;++i) {ok=session.submit(units[i].bytes,units[i].size,sequence++,got);any=any || got;}
            }
        }
        if(ok && (sustained || !any)) {ok=session.drain(got);any=any || got;}
        uint64_t end=microseconds();
        if(sustained) {
            const auto& m=session.results();
            // Fixture source is 60fps, one visible output per packet. Hidden VP9
            // frames are not counted as additional visible source frames here.
            bool complete=packets==expectedPackets && m.pictures==expectedPackets;
            note("sustained_result size=%ux%u pass=%u packets=%u expected=%u calls=%llu flush_calls=%llu pictures=%llu driver_us=%llu max_call_us=%llu over_60fps_budget=%llu over_30fps_budget=%llu wall_us=%llu count_match=%d",
                 width,height,pass,packets,expectedPackets,(unsigned long long)m.calls,(unsigned long long)m.flushCalls,(unsigned long long)m.pictures,
                 (unsigned long long)m.totalUs,(unsigned long long)m.maxUs,(unsigned long long)m.over60,
                 (unsigned long long)m.over30,(unsigned long long)(end>=begin?end-begin:0),complete);
            ok=ok && complete && m.calls>0 && m.totalUs>0;
        }
#ifdef PSTUBE_NATIVE_PRESENT
        if(presenter) {presenter->report(width,height);ok=presenter->finishAudio() && ok;}
#endif
        bool released=session.close();ok=ok && any && released;
        note("fixture_end success=%d hardware_picture=%d cleanup=%d",ok,any,released);
    }
    free(bytes);fclose(source);return ok;
}
#endif
}
__attribute__((used,section(".data.rel.ro")))
const char* const nativeProbeName="PStube Native Probe 0.21";
int main(int argc,char** argv) {
    noteEpoch=microseconds();
#ifndef PSTUBE_REGISTERED_TITLE
    (void)argc;(void)argv;
    logFile=fopen("/data/pstube-react-native-v046.log","w");
    if(!logFile) return 1;
    note("PStube Native Probe 0.21 context=websrv_payload guarded=1");
    note("native_calls_blocked=1 reason=registered_title_runtime_required");
    note("AGC_modules_loaded=0 decoder_calls=0 allocations=0 title_registration=0");
    note("console_file_writes=/data_only stable_beta_untouched=1");
    using Notify=int(*)(int,void*,size_t,int);
    auto notify=reinterpret_cast<Notify>(dlsym(RTLD_DEFAULT,"sceKernelSendNotificationRequest"));
    if(notify) {struct {char reserved[45];char message[3075];} n{};snprintf(n.message,sizeof(n.message),"PStube: native decoding needs registered-title runtime. Safe probe complete; beta unchanged.");notify(0,&n,sizeof(n),0);}
    note("probe_complete success=1 hardware_decode_tested=0");
    fclose(logFile);return 0;
#else
    bool decode=true;
    for(int i=1;i<argc;++i) if(strcmp(argv[i],"--decode")==0) decode=true;
    // ShadowMount exposes /data in this isolated title. Keep diagnostics outside
    // download0's container so they survive sandbox teardown and FTP can read them.
    #ifdef PSTUBE_NATIVE_HTTPS
    logFile=fopen("/data/pstube-v2.0.0.log","a");if(logFile){fprintf(logFile,"\n=== PStube 2.0.0 launch ===\n");fflush(logFile);}
#elif defined(PSTUBE_NATIVE_HTTP)
    logFile=fopen("/data/pstube-react-native-title-v046.log","w");
#elif defined(PSTUBE_NATIVE_BUFFERED)
    logFile=fopen("/data/pstube-react-native-title-v046.log","w");
#elif defined(PSTUBE_NATIVE_MEDIA)
    logFile=fopen("/data/pstube-react-native-title-v046.log","w");
#elif defined(PSTUBE_NATIVE_AUDIO)
    logFile=fopen("/data/pstube-react-native-title-v046.log","w");
#elif defined(PSTUBE_NATIVE_PACED)
    logFile=fopen("/data/pstube-react-native-title-v046.log","w");
#elif defined(PSTUBE_NATIVE_PRESENT)
    logFile=fopen("/data/pstube-react-native-title-v046.log","w");
#elif defined(PSTUBE_NATIVE_SUSTAINED)
    logFile=fopen("/data/pstube-react-native-title-v046.log","w");
#else
    logFile=fopen("/data/pstube-react-native-title-v046.log","w");
#endif
    if(!logFile) logFile=fopen("/download0/pstube-native-v046.log","w");
    if(!logFile) note("log_open_failed errno=%d continuing_with_kernel_log=1",errno);
    note("PStube Native Probe 1.08 process=registered_native_title mode=picture software_fallback=0");
    int user=-1;int init=sceUserServiceInitialize(nullptr);int status=sceUserServiceGetInitialUser(&user);
    note("real_user_session rc=0x%08x init=0x%08x present=%d",(unsigned)status,(unsigned)init,status==0 && user>=0);
    if(status!=0 || user<0) {note("context_rejected=1 decoder_calls=0");if(logFile) fclose(logFile);return 1;}
    pstube_native::DecoderApi api{};bool ok=bindApi(api);
#ifdef PSTUBE_NATIVE_ALLOC_AUDIT
    struct ProcessMediaPool {
        pstube_native::DecoderApi& api;int64_t offset=-1;void* address=nullptr;bool bound=false;size_t bytes=0;
        bool open(){
            using Pool=pstube_native::LiveAllocationPool;
            for(size_t target:{Pool::MaxBytes,Pool::MaxBytes/2,Pool::Bytes}){
                int64_t candidate=-1;void* mapping=nullptr;
                if(api.allocateDirect(0,api.directLimit(),target,0x4000,12,&candidate))continue;
                int rc=api.mapDirect(&mapping,target,0x33,0,candidate,0x4000);
                if(!rc && mapping && pstube_native::liveAllocationPool.bind(mapping,target)){
                    offset=candidate;address=mapping;bytes=target;bound=true;
                    note("native_process_media_pool bound=1 bytes=%zu",bytes);return true;
                }
                if(!rc && mapping)api.unmap(mapping,target);
                api.releaseDirect(candidate,target);
            }
            note("native_process_media_pool bound=0");return false;
        }
        ~ProcessMediaPool(){
            if(bound && !pstube_native::liveAllocationPool.unbind()){
                note("native_process_media_pool retained=1 live=%u",pstube_native::liveAllocationPool.live);return;
            }
            if(address)api.unmap(address,bytes);
            if(offset>=0)api.releaseDirect(offset,bytes);
        }
    } mediaPool{api};if(ok)ok=mediaPool.open();
#endif
    note("native_allocator_mode restored_v176=1 process_pool=1 cached_controls=1");
#ifdef PSTUBE_NATIVE_MEDIA
    if(ok){ok=pstube_native::nativeWorkerAttributes.prepare();note("native_worker_attributes prepared=%d stack_bytes=1048576 before_browse=1",ok);}
#endif
    unsigned pictures=0;
    if(ok && !decode) {
        pstube_native::DecoderSession session(api,note);
        ok=session.open(1920,1080,false);note("allocation_probe ready=%d picture_decode_tested=0",ok);
        ok=session.close() && ok;
    } else if(ok) {
#ifdef PSTUBE_NATIVE_MEDIA
        note("compressed_media_probe version=0.26 input=local_webm_vp9_opus duration=12 network=0");
#ifdef PSTUBE_NATIVE_POOL_PROBE
        note("guarded_motion_begin network=1 audio=1 real_video=1 written_output_guard=1 pipeline=4 resolution_stages=1440_control,2160_target");
        pstube_native::NativePresenter presenter(note,microseconds);bool recovery=presenter.open();
        bool measured=false;int networkResult=sceNetInit();note("guarded_motion_net_init rc=0x%08x",(unsigned)networkResult);
        CURLcode curlResult=curl_global_init(CURL_GLOBAL_DEFAULT);
        pstube_native::NativeControls controls(timingNote,microseconds);
        bool controlsReady=recovery && curlResult==CURLE_OK && controls.open(user);
        if(controlsReady){
            controls.enableSeeking();
            controls.setUi(pstube_native::NativePresenter::notifyPlayerUi,&presenter);
            pstube_native::MediaControlPoll=pstube_native::NativeControls::poll;
            pstube_native::MediaControlContext=&controls;
            note("youtube_controller_test active_path=guarded_motion cross_pause_resume=1 circle_options_stop=1 free_control=1 cross_pause=1 right_left_seek=1 triangle_quality=1 circle_stop=1");
            pstube_native::CapturedReplayAction=pstube_native::runCapturedReplayComparison;
            measured=pstube_native::runNativeBetaUi(api,presenter,controls,timingNote,microseconds);
        }
        controls.report();bool controlsClosed=controls.close();
        measured=measured && controlsClosed && !controls.failed;
        note("youtube_controller_test_result ok=%d",measured);
        pstube_native::MediaControlPoll=nullptr;pstube_native::MediaControlContext=nullptr;
        if(curlResult==CURLE_OK)curl_global_cleanup();
        note("guarded_motion_result ok=%d",measured);
#ifndef PSTUBE_NATIVE_BETA_UI
        FILE* recoveryFile=recovery?fopen("/app0/fixtures/av-1440.webm","rb"):nullptr;
        auto* recoveryBytes=recoveryFile?static_cast<uint8_t*>(av_malloc(65536)):nullptr;
        auto* recoveryIo=recoveryBytes?avio_alloc_context(recoveryBytes,65536,0,recoveryFile,pstube_native::mediaRead,nullptr,pstube_native::mediaSeek):nullptr;
        recovery=recovery && recoveryIo;
        if(recovery)recovery=pstube_native::playBuffered(api,presenter,timingNote,microseconds,nullptr,recoveryIo,9,2560,1440,4,false,false,false,true);
        if(recoveryIo){av_freep(&recoveryIo->buffer);avio_context_free(&recoveryIo);}else av_free(recoveryBytes);
        if(recoveryFile && fclose(recoveryFile))recovery=false;
        note("local_pool_recovery ok=%d",recovery);ok=measured && recovery;
#else
        ok=measured;
#endif
#elif defined(PSTUBE_NATIVE_HTTPS)
        pstube_native::NativePresenter presenter(note,microseconds);ok=presenter.open();
        note("remote_https_probe version=0.94 verify_peer=1 verify_host=2 ring_bytes=2097152 output=1080p");
        note("timed_media_logging routine_frame_messages=0 errors_and_summaries=1");
        if(ok){ok=pstube_native::playRemoteHttps(api,presenter,timingNote,microseconds,user);if(ok)++pictures;}
#elif defined(PSTUBE_NATIVE_HTTP)
        pstube_native::NativePresenter presenter(note,microseconds);ok=presenter.open();
        note("http_media_probe version=0.28 ring_bytes=2097152 input=loopback_http fixture=local synthetic_stall_us=200000 network_remote=0");
        if(ok){ok=pstube_native::playHttp(api,presenter,note,microseconds,user);if(ok)++pictures;}
#elif defined(PSTUBE_NATIVE_BUFFERED)
        pstube_native::NativePresenter presenter(note,microseconds);ok=presenter.open();
        note("buffered_media_probe version=0.27 prebuffer_blocks=6 pcm_capacity_blocks=16 input_delay_us=30000 delay_every_demux_packets=64 network=0");
        if(ok) {ok=pstube_native::playBuffered(api,presenter,note,microseconds,user);if(ok)++pictures;}
#else
        pstube_native::NativePresenter presenter(note,microseconds);ok=presenter.open();
        if(ok) {ok=pstube_native::playCompressed(api,presenter,note,microseconds,user);if(ok)++pictures;}
#endif
        presenter.close();
#elif defined(PSTUBE_NATIVE_PRESENT)
#ifdef PSTUBE_NATIVE_AUDIO
        note("native_audio_probe version=0.25 output=1080p input=1080p_1440p_2160p pcm_stereo=48000 synthetic_beep_flash=1 network=0 compressed_audio=0");
#else
        note("presentation_probe version=0.23 output=1080p input=1080p_1440p_2160p source_fps=60 audio=0 gpu_conversion=0");
        #endif
        pstube_native::NativePresenter presenter(note,microseconds);
        ok=presenter.open();
#ifdef PSTUBE_NATIVE_PACED
        note("paced_probe audio_test=1_if_v025 version=0.24 rounds=5 batches=15 total_source_frames=1800 expected_source_seconds=30 flip_marker_confirmation=1");
        for(unsigned pass=0;ok && pass<5;++pass) {
            ok=fixture(api,"vp9-1080.ivf",1920,1080,false,true,pass,&presenter);if(ok) ++pictures;
            if(ok) {ok=fixture(api,"vp9-1440.ivf",2560,1440,false,true,pass,&presenter);if(ok) ++pictures;}
            if(ok) {ok=fixture(api,"vp9-2160.ivf",3840,2160,false,true,pass,&presenter);if(ok) ++pictures;}
        }
#else
        if(ok) {ok=fixture(api,"vp9-1080.ivf",1920,1080,false,true,0,&presenter);if(ok) ++pictures;}
        if(ok) {ok=fixture(api,"vp9-1440.ivf",2560,1440,false,true,0,&presenter);if(ok) ++pictures;}
        if(ok) {ok=fixture(api,"vp9-2160.ivf",3840,2160,false,true,0,&presenter);if(ok) ++pictures;}
        #endif
        presenter.close();
#elif defined(PSTUBE_NATIVE_SUSTAINED)
        note("sustained_probe version=0.22 rounds=3 local_fixture_frames=120 source_fps=60 rendering=0 audio=0");
        for(unsigned pass=0;ok && pass<3;++pass) {
            ok=fixture(api,"vp9-1440.ivf",2560,1440,false,true,pass);if(ok) ++pictures;
            if(ok) {ok=fixture(api,"vp9-2160.ivf",3840,2160,false,true,pass);if(ok) ++pictures;}
        }
#else
        ok=fixture(api,"avc-720.h264",1280,720,true);if(ok) ++pictures;
        if(ok) {ok=fixture(api,"vp9-1080.ivf",1920,1080,false);if(ok) ++pictures;}
        if(ok) {ok=fixture(api,"vp9-1440.ivf",2560,1440,false);if(ok) ++pictures;}
        if(ok) {ok=fixture(api,"vp9-2160.ivf",3840,2160,false);if(ok) ++pictures;}
#endif
    }
#ifdef PSTUBE_NATIVE_ALLOC_AUDIT
    note("native_process_media_pool_limits records=%zu bytes=%zu record_exhausted=%u space_exhausted=%u",pstube_native::LiveAllocationPool::RecordCapacity,pstube_native::liveAllocationPool.capacity(),pstube_native::liveAllocationPool.recordExhausted,pstube_native::liveAllocationPool.spaceExhausted);
    note("native_process_media_pool_usage live=%u peak=%u recovered=%u invalid=%u",pstube_native::liveAllocationPool.live,pstube_native::liveAllocationPool.peak,pstube_native::liveAllocationPool.recoveries,pstube_native::liveAllocationPool.invalid);
#endif
    note("probe_complete success=%d fixture_pictures=%u registered_context_required_if_decode_rejected=1",ok,pictures);
    if(logFile) fclose(logFile);logFile=nullptr;
    // A native title exits through SystemService, not libkernel's raw exit syscall.
    fflush(nullptr);
    int exitRc=sceSystemServiceLoadExec("exit",nullptr);
    note("native_exit_request_returned rc=0x%08x close_test_from_home_if_needed=1",(unsigned)exitRc);
    for(;;) sceKernelUsleep(100000);

#endif
}
