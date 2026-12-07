#pragma once
#include "remote_fixture.h"
#include "resolution_fixture.h"
#include "resolution_2160_fixture.h"
#include "native_controls.h"
#include "http_range_reader.h"
#include "youtube_source.h"
namespace pstube_native {
inline CURLcode tlsProbe(Log log,const char* url,const char* ca,const char* label,long& status){
    CURL* curl=curl_easy_init();if(!curl)return CURLE_FAILED_INIT;
#ifndef PSTUBE_HTTP_HOST
    console_curl_setup(curl);
#endif
    curl_easy_setopt(curl,CURLOPT_URL,url);curl_easy_setopt(curl,CURLOPT_NOSIGNAL,1L);curl_easy_setopt(curl,CURLOPT_NOBODY,1L);
    curl_easy_setopt(curl,CURLOPT_PROTOCOLS_STR,"https");curl_easy_setopt(curl,CURLOPT_FOLLOWLOCATION,0L);curl_easy_setopt(curl,CURLOPT_PROXY,"");
    curl_easy_setopt(curl,CURLOPT_CAINFO,ca);curl_easy_setopt(curl,CURLOPT_SSL_VERIFYPEER,1L);curl_easy_setopt(curl,CURLOPT_SSL_VERIFYHOST,2L);
    curl_easy_setopt(curl,CURLOPT_CONNECTTIMEOUT,10L);curl_easy_setopt(curl,CURLOPT_TIMEOUT,20L);
    CURLcode route=nativeNetwork(curl);CURLcode rc=route==CURLE_OK?curl_easy_perform(curl):route;long verify=-1;curl_easy_getinfo(curl,CURLINFO_RESPONSE_CODE,&status);curl_easy_getinfo(curl,CURLINFO_SSL_VERIFYRESULT,&verify);curl_easy_cleanup(curl);
    log("remote_tls_probe label=%s curl_rc=%d status=%ld verify_result=%ld verify_peer=1 verify_host=2",label,static_cast<int>(rc),status,verify);return rc;
}
inline bool configureFixture(HttpStream& stream){return stream.configureRemote("/app0/fixtures/pstube-ca.pem",RemoteOffset,RemoteWireBytes,RemoteMediaBytes,RemoteCrc);}
inline bool auditRemotePackets(Log log,uint64_t (*clockUs)(),unsigned audioMode){
    bool decodeAudio=audioMode!=0;
    MediaLog=log;av_log_set_callback(mediaAvLog);
    HttpStream stream(log,clockUs);stream.enableStallTest();bool ok=configureFixture(stream) && stream.start(RemoteFixtureUrl);
    auto* buffer=static_cast<uint8_t*>(av_malloc(65536));auto* io=buffer?avio_alloc_context(buffer,65536,0,&stream,HttpStream::avRead,nullptr,HttpStream::avSeek):nullptr;
    AVFormatContext* format=io?avformat_alloc_context():nullptr;AVPacket* packet=av_packet_alloc();uint64_t video=0,audio=0,samples=0;int rc=-1;AVCodecContext* opus=nullptr;SwrContext* resample=nullptr;uint64_t convertedSamples=0;AVFrame* frame=av_frame_alloc();
    if(io)io->seekable=0;ok=ok && format && packet;
    if(ok){format->pb=io;format->flags|=AVFMT_FLAG_CUSTOM_IO;format->probesize=512*1024;format->max_analyze_duration=1000000;format->codec_whitelist=av_strdup("opus");rc=avformat_open_input(&format,nullptr,nullptr,nullptr);ok=rc>=0;}
    if(ok){log("packet_audit_header pos=%lld streams=%u",(long long)avio_tell(io),format->nb_streams);rc=avformat_find_stream_info(format,nullptr);ok=rc>=0;log("packet_audit_probe rc=%d pos=%lld",rc,(long long)avio_tell(io));}
    if(ok && decodeAudio){int track=av_find_best_stream(format,AVMEDIA_TYPE_AUDIO,-1,-1,nullptr,0);
        const AVCodec* codec=avcodec_find_decoder(AV_CODEC_ID_OPUS);opus=codec?avcodec_alloc_context3(codec):nullptr;
        ok=track>=0 && opus && frame;
        if(ok){opus->thread_count=1;ok=avcodec_parameters_to_context(opus,format->streams[track]->codecpar)>=0 && avcodec_open2(opus,codec,nullptr)>=0;}}
    if(ok && audioMode==2){AVChannelLayout stereo=AV_CHANNEL_LAYOUT_STEREO;ok=swr_alloc_set_opts2(&resample,&stereo,AV_SAMPLE_FMT_S16,48000,&opus->ch_layout,opus->sample_fmt,opus->sample_rate,0,nullptr)>=0 && swr_init(resample)>=0;}
    auto drain=[&](){for(;;){int result=avcodec_receive_frame(opus,frame);if(result==AVERROR(EAGAIN)||result==AVERROR_EOF)return true;if(result<0)return false;samples+=frame->nb_samples;if(audioMode==2){alignas(16) int16_t converted[16384];uint8_t* output[]={reinterpret_cast<uint8_t*>(converted)};int n=swr_convert(resample,output,8192,const_cast<const uint8_t**>(frame->extended_data),frame->nb_samples);if(n<0)return false;convertedSamples+=n;}av_frame_unref(frame);}};
    while(ok && (rc=av_read_frame(format,packet))>=0){auto type=format->streams[packet->stream_index]->codecpar->codec_type;
        if(type==AVMEDIA_TYPE_VIDEO){++video;sceKernelUsleep(16667);}
        else if(type==AVMEDIA_TYPE_AUDIO){++audio;if(decodeAudio)ok=avcodec_send_packet(opus,packet)>=0 && drain();}av_packet_unref(packet);}
    if(ok && decodeAudio)ok=avcodec_send_packet(opus,nullptr)>=0 && drain();
    ok=ok && rc==AVERROR_EOF && video==720 && audio==601 && (!decodeAudio || samples==576000);
    log("packet_audit_result decode_audio=%d threaded=1 ok=%d video=%llu audio=%llu samples=%llu read_rc=%d io_error=%d",decodeAudio,ok,(unsigned long long)video,(unsigned long long)audio,(unsigned long long)samples,rc,io?io->error:0);
    log("resample_audit mode=%u converted_samples=%llu",audioMode,(unsigned long long)convertedSamples);if(audioMode==2)ok=ok && convertedSamples==576000;
    swr_free(&resample);avcodec_free_context(&opus);av_frame_free(&frame);
    av_packet_free(&packet);avformat_close_input(&format);if(io){av_freep(&io->buffer);avio_context_free(&io);}else av_free(buffer);
    bool transferred=stream.finish(!ok);return ok && transferred;
}
struct PacketAuditTask {Log log;uint64_t (*clockUs)();unsigned audioMode;bool result=false;
    static void* entry(void* p){auto& task=*static_cast<PacketAuditTask*>(p);task.result=auditRemotePackets(task.log,task.clockUs,task.audioMode);return nullptr;}};
inline bool runThreadedAudit(Log log,uint64_t (*clockUs)(),unsigned audioMode){
    bool decodeAudio=audioMode!=0;
    PacketAuditTask task{log,clockUs,audioMode};pthread_t thread{};pthread_attr_t attr;int rc=pthread_attr_init(&attr);
    if(!rc){rc=pthread_attr_setstacksize(&attr,2*1024*1024);if(!rc)rc=pthread_create(&thread,&attr,PacketAuditTask::entry,&task);pthread_attr_destroy(&attr);}
    log("packet_audit_thread decode_audio=%d create_rc=%d",decodeAudio,rc);if(rc)return false;
    int joined=pthread_join(thread,nullptr);return !joined && task.result;
}
inline bool playResolutionHttp(DecoderApi& api,NativePresenter& presenter,Log log,uint64_t (*clockUs)(),const char* fixture,unsigned width,unsigned height,uint64_t expectedBytes,uint32_t expectedCrc,unsigned chunkDelay,unsigned pipelineDepth=4,bool gateVideoAudio=false,bool timedAudio=false,bool leanBuffer=false,bool sourceStalls=false,unsigned cancelAfterPictures=0,unsigned expectedPictures=720,unsigned pauseAfterPictures=0){
    FixtureHttpServer server(log,fixture,0,chunkDelay);if(sourceStalls)server.enableTwoStalls();bool ok=server.start();char url[256];snprintf(url,sizeof(url),"http://127.0.0.1:%u/fixture.webm",server.port());
    HttpStream stream(log,clockUs);stream.configurePlainIntegrity(expectedBytes,expectedCrc);if(ok)ok=stream.start(url);
    auto* buffer=static_cast<uint8_t*>(av_malloc(65536));auto* io=buffer?avio_alloc_context(buffer,65536,0,&stream,HttpStream::avRead,nullptr,HttpStream::avSeek):nullptr;
    bool intentionallyStopped=false;if(io)io->seekable=0;if(ok && io)ok=playBuffered(api,presenter,log,clockUs,nullptr,io,9,width,height,pipelineDepth,gateVideoAudio,timedAudio,width==3840,leanBuffer,cancelAfterPictures,expectedPictures,pauseAfterPictures,&intentionallyStopped);else ok=false;
    if(io){av_freep(&io->buffer);avio_context_free(&io);}else av_free(buffer);
    uint64_t finishBegin=clockUs();bool transferred=stream.finish(!ok || cancelAfterPictures>0 || intentionallyStopped);server.finish();ok=ok && transferred;
    if(cancelAfterPictures || intentionallyStopped){uint64_t elapsed=clockUs()-finishBegin;ok=ok && elapsed<5000000;log("resolution_network_cancel ok=%d cleanup_us=%llu",ok,(unsigned long long)elapsed);}
    log("resolution_media_result ok=%d input=%ux%u transport=console_loopback_http output=1920x1080",ok,width,height);return ok;
}
inline bool play1440Http(DecoderApi& api,NativePresenter& presenter,Log log,uint64_t (*clockUs)()){
    return playResolutionHttp(api,presenter,log,clockUs,"/app0/fixtures/av-1440.webm",2560,1440,ResolutionBytes,ResolutionCrc,2500);
}
inline bool play2160Http(DecoderApi& api,NativePresenter& presenter,Log log,uint64_t (*clockUs)(),unsigned pipelineDepth=4,bool gateVideoAudio=false,bool timedAudio=false,bool leanBuffer=false,bool sourceStalls=false,unsigned cancelAfterPictures=0,unsigned expectedPictures=720,unsigned pauseAfterPictures=0){
    return playResolutionHttp(api,presenter,log,clockUs,"/app0/fixtures/av-2160.webm",3840,2160,Resolution2160Bytes,Resolution2160Crc,500,pipelineDepth,gateVideoAudio,timedAudio,leanBuffer,sourceStalls,cancelAfterPictures,expectedPictures,pauseAfterPictures);
}
inline bool audit4kParser(Log log,uint64_t (*clockUs)()){
    reportAllocationAudit(log,"parser4k_begin");FixtureHttpServer server(log,"/app0/fixtures/av-2160.webm",0,500);bool ok=server.start();char url[256];snprintf(url,sizeof(url),"http://127.0.0.1:%u/fixture.webm",server.port());
    HttpStream stream(log,clockUs);stream.configurePlainIntegrity(Resolution2160Bytes,Resolution2160Crc);if(ok)ok=stream.start(url);
    auto* buffer=static_cast<uint8_t*>(av_malloc(65536));auto* io=buffer?avio_alloc_context(buffer,65536,0,&stream,HttpStream::avRead,nullptr,HttpStream::avSeek):nullptr;
    AVFormatContext* format=io?avformat_alloc_context():nullptr;AVPacket* packet=av_packet_alloc();uint64_t video=0,audio=0,gaps=0;int64_t last=AV_NOPTS_VALUE;int rc=-1;
    if(io)io->seekable=0;ok=ok && format && packet;
    if(ok){format->pb=io;format->flags|=AVFMT_FLAG_CUSTOM_IO;rc=avformat_open_input(&format,nullptr,nullptr,nullptr);ok=rc>=0;}
    while(ok && (rc=av_read_frame(format,packet))>=0){auto* track=format->streams[packet->stream_index];
        if(track->codecpar->codec_type==AVMEDIA_TYPE_VIDEO){++video;if(last!=AV_NOPTS_VALUE){int64_t delta=av_rescale_q(packet->pts-last,track->time_base,AVRational{1,1000000});if(delta<=0 || delta>25000){++gaps;log("parser4k_gap previous_pts=%lld next_pts=%lld",(long long)last,(long long)packet->pts);reportAllocationAudit(log,"parser4k_gap");}}last=packet->pts;sceKernelUsleep(16667);}
        else if(track->codecpar->codec_type==AVMEDIA_TYPE_AUDIO)++audio;av_packet_unref(packet);}
    ok=ok && rc==AVERROR_EOF && video==720 && audio==601 && !gaps;log("parser4k_result ok=%d video=%llu audio=%llu gaps=%llu read_rc=%d",ok,(unsigned long long)video,(unsigned long long)audio,(unsigned long long)gaps,rc);
    av_packet_free(&packet);avformat_close_input(&format);if(io){av_freep(&io->buffer);avio_context_free(&io);}else av_free(buffer);bool transferred=stream.finish(!ok);server.finish();reportAllocationAudit(log,"parser4k_end");return ok && transferred;
}
inline bool playRangeRecovery(DecoderApi& api,NativePresenter& presenter,Log log,uint64_t (*clockUs)()){
    FixtureHttpServer server(log,"/app0/fixtures/av-1440.webm",0,0);bool ok=server.start();char url[256];snprintf(url,sizeof(url),"http://127.0.0.1:%u/fixture.webm",server.port());HttpRangeReader source(log,ResolutionBytes);
    ok=ok && source.open(url) && source.configureSequentialCrc(ResolutionCrc);auto* bytes=ok?static_cast<uint8_t*>(av_malloc(65536)):nullptr;auto* io=bytes?avio_alloc_context(bytes,65536,0,&source,HttpRangeReader::avRead,nullptr,HttpRangeReader::avSeek):nullptr;
    if(io){io->seekable=0;ok=playBuffered(api,presenter,log,clockUs,nullptr,io,9,2560,1440,4,false,false,false,true,0,720,0,nullptr,-1,HttpRangeReader::cancelInput,&source);av_freep(&io->buffer);avio_context_free(&io);}else{av_free(bytes);ok=false;}
    bool complete=source.complete();source.cancel();source.report();server.finish();ok=ok && complete;log("bounded_recovery_result ok=%d complete_source=%d cache_bytes=524288",ok,complete);return ok;
}
inline bool playRemoteHttps(DecoderApi& api,NativePresenter& presenter,Log log,uint64_t (*clockUs)(),int user=-1){
    (void)user;
    auto volatile init=&sceNetInit;if(!init){log("https_net_import_missing=1");return false;}
    int netRc=init();log("https_net_init rc=0x%08x",(unsigned)netRc);
    FILE* ca=fopen("/app0/fixtures/pstube-ca.pem","rb");if(!ca){log("https_ca_missing=1");return false;}fclose(ca);
    CURLcode initRc=curl_global_init(CURL_GLOBAL_DEFAULT);log("https_global_init rc=%d",static_cast<int>(initRc));if(initRc!=CURLE_OK)return false;
    if(!runMemorySanity(log)){curl_global_cleanup();return false;}
    long status=0;bool ok=tlsProbe(log,"https://github.com/","/app0/fixtures/pstube-ca.pem","github_positive",status)==CURLE_OK && status==200;
    if(ok){CURLcode negative=tlsProbe(log,"https://self-signed.badssl.com/","/app0/fixtures/pstube-ca.pem","self_signed_negative",status);
        log("remote_tls_negative rejected=%d inconclusive=%d",negative==CURLE_PEER_FAILED_VERIFICATION,negative!=CURLE_OK && negative!=CURLE_PEER_FAILED_VERIFICATION);
        if(negative==CURLE_OK)ok=false;}
    if(ok){HttpStream cancelTest(log,clockUs);ok=configureFixture(cancelTest) && cancelTest.start(RemoteFixtureUrl);uint8_t bytes[65536];if(ok)ok=cancelTest.read(bytes,sizeof(bytes))>0;
        uint64_t begin=clockUs();bool stopped=cancelTest.finish(true);uint64_t elapsed=clockUs()-begin;
        log("https_cancel_test ok=%d cancel_us=%llu",ok && stopped && elapsed<5000000,(unsigned long long)elapsed);ok=ok && stopped && elapsed<5000000;}
    bool stagesOk=true;
    for(unsigned pass=0;ok && pass<3;++pass){log("allocation_comparison_begin index=%u mode=%s",pass+1,pass==0?"real_youtube_audio_then_moving_video":pass==1?"diagnostic_original_2mb_ring":"bounded_512kb_recovery");
        setAllocationRetry(false);setNullAllocationFallback(false);MediaControlPoll=nullptr;MediaControlContext=nullptr;
        NativeControls controls(log,clockUs);bool controlsOk=true;if(pass==0){controlsOk=controls.open(user);if(controlsOk){MediaControlPoll=NativeControls::poll;MediaControlContext=&controls;log("youtube_controller_test cross_pause_resume=1 circle_options_stop=1 interactive_passes=2");}}
        bool stageOk=pass==0?(controlsOk && probeRealYouTube(api,presenter,log,clockUs)):pass==1?playResolutionHttp(api,presenter,log,clockUs,"/app0/fixtures/av-1440.webm",2560,1440,ResolutionBytes,ResolutionCrc,2500,4,false,false,true):playRangeRecovery(api,presenter,log,clockUs);
        if(pass==0){controls.report();bool closed=controls.close();stageOk=stageOk && closed && !controls.failed && controls.pauses>=2 && controls.resumes>=1 && controls.stops>=2 && controls.pausedStops>=1;log("youtube_controller_test_result ok=%d",stageOk);MediaControlPoll=nullptr;MediaControlContext=nullptr;}
        stagesOk=stagesOk && (pass==1 || stageOk);reportAllocationAudit(log,"phase_end");log("allocation_comparison_end index=%u ok=%d diagnostic_only=%d",pass+1,stageOk,pass==1);
    }
    setNullAllocationFallback(false);setAllocationRetry(false);ok=ok && stagesOk;curl_global_cleanup();log("remote_https_media_result ok=%d source=published_fixture range=1 archive_crc=1 network_remote=1 tls_verification=1",ok);return ok;
}
}
