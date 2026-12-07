#pragma once
#include "buffered_demux.h"
namespace pstube_native {
inline bool playBuffered(DecoderApi& api,NativePresenter& presenter,Log log,uint64_t (*clockUs)(),const char* path="/app0/fixtures/av-1080.webm",AVIOContext* external=nullptr,unsigned isolationStage=0,unsigned expectedWidth=1920,unsigned expectedHeight=1080,unsigned pipelineDepth=4,bool gateVideoAudio=false,bool timedAudio=false,bool strictFixturePts=false,bool leanBuffer=false,unsigned cancelAfterPictures=0,unsigned expectedPictures=720,unsigned pauseAfterPictures=0,bool* intentionallyStopped=nullptr,int64_t seekStartUs=-1,void (*cancelInput)(void*)=nullptr,void* cancelContext=nullptr){
    if(intentionallyStopped)*intentionallyStopped=false;
    MediaLog=log;MediaSerializeVideoAudio=gateVideoAudio;log("native_av_test serialize_video_audio=%d timed_audio=%d",gateVideoAudio,timedAudio);MediaSerializeAudioParser=isolationStage==6 || isolationStage==7 || isolationStage==8 || isolationStage==9;MediaFairAudioParser=isolationStage==7 || isolationStage==8 || isolationStage==9;av_log_set_callback(mediaAvLog);bool audioOnly=isolationStage==1 || isolationStage==3 || isolationStage==4;log("isolation_playback_begin stage=%u hardware=%d presentation=%d",isolationStage,!audioOnly,isolationStage==0 || isolationStage==6 || isolationStage==7 || isolationStage==8 || isolationStage==9);log("media_stage=enter");
    auto volatile aligned=&posix_memalign;
    log("media_runtime posix_memalign_present=%d",aligned!=nullptr);
    if(!aligned) return false;

    FILE* file=external?nullptr:fopen(path,"rb");if(!external && !file){log("media_file_missing=1");return false;}
    log("media_stage=file_opened enter_av_malloc=1");
    auto* buffer=external?nullptr:static_cast<uint8_t*>(av_malloc(65536));log("media_stage=av_malloc present=%d",buffer!=nullptr);
    AVIOContext* io=external?external:buffer?avio_alloc_context(buffer,65536,0,file,mediaRead,nullptr,mediaSeek):nullptr;
    log("media_stage=avio present=%d",io!=nullptr);
    AVFormatContext* input=io?avformat_alloc_context():nullptr;AVCodecContext* audioDecoder=nullptr;SwrContext* resampler=nullptr;
    log("media_stage=format_alloc present=%d",input!=nullptr);
    AVPacket* packet=av_packet_alloc();AVFrame* frame=av_frame_alloc();log("media_stage=packet_frame_alloc packet=%d frame=%d",packet!=nullptr,frame!=nullptr);MediaPcm pcm(log,clockUs);DecoderSession decoder(api,timingNoteForMedia,clockUs);
    pcm.configureSampleClock(isolationStage==9);bool ok=input && packet && frame && pcm.configureCapacity(leanBuffer?8:isolationStage==8?64:16);int rc=-1,video=-1,audio=-1;uint64_t videoPackets=0,audioSamples=0;
    if(ok){input->pb=io;input->flags|=AVFMT_FLAG_CUSTOM_IO;input->probesize=512*1024;input->max_analyze_duration=1000000;input->codec_whitelist=av_strdup("opus");log("media_stage=enter_open_input");rc=avformat_open_input(&input,nullptr,nullptr,nullptr);log("media_stage=open_input rc=%d",rc);ok=rc>=0;}
    if(ok){log("media_header io_pos=%lld streams=%u flags=0x%x",(long long)avio_tell(io),input->nb_streams,input->flags);
        // This controlled Matroska fixture contains complete track metadata.
        // Avoid decoder-assisted probing so retained probe packets are isolated.
        if(!external){rc=avformat_find_stream_info(input,nullptr);ok=rc>=0;}
        else log("media_stream_info skipped=1 source=complete_matroska_fixture");}
    if(ok){video=av_find_best_stream(input,AVMEDIA_TYPE_VIDEO,-1,-1,nullptr,0);audio=av_find_best_stream(input,AVMEDIA_TYPE_AUDIO,-1,-1,nullptr,0);ok=video>=0 && audio>=0;}
    if(ok){auto* v=input->streams[video]->codecpar;ok=v->codec_id==AV_CODEC_ID_VP9 && v->width==static_cast<int>(expectedWidth) && v->height==static_cast<int>(expectedHeight);
        if(ok && seekStartUs>=0){int64_t target=av_rescale_q(seekStartUs,AVRational{1,1000000},input->streams[video]->time_base);
            rc=avformat_seek_file(input,video,INT64_MIN,target,target,AVSEEK_FLAG_BACKWARD);ok=rc>=0;log("media_seek requested_us=%lld rc=%d io_pos=%lld",(long long)seekStartUs,rc,(long long)avio_tell(io));}
        auto* a=input->streams[audio]->codecpar;const AVCodec* codec=avcodec_find_decoder(a->codec_id);audioDecoder=codec?avcodec_alloc_context3(codec):nullptr;
        if(audioDecoder){audioDecoder->thread_count=1;rc=avcodec_parameters_to_context(audioDecoder,a);if(rc>=0)rc=avcodec_open2(audioDecoder,codec,nullptr);}else rc=-1;ok=ok && rc>=0;
        log("media_tracks video=%d audio=%d video_codec=vp9 audio_codec=%s native_video_only=1",video,audio,avcodec_get_name(a->codec_id));}
    if(ok){AVChannelLayout stereo=AV_CHANNEL_LAYOUT_STEREO;rc=swr_alloc_set_opts2(&resampler,&stereo,AV_SAMPLE_FMT_S16,48000,&audioDecoder->ch_layout,audioDecoder->sample_fmt,audioDecoder->sample_rate,0,nullptr);ok=rc>=0 && swr_init(resampler)>=0 && (timedAudio?pcm.openTimedSink():isolationStage==4?pcm.openPortOnlySink():isolationStage==3?pcm.openTimedSink():pcm.open()) && (audioOnly || decoder.open(expectedWidth,expectedHeight,false,pipelineDepth));}
    MediaConsumer consumer{presenter,pcm,log,clockUs};consumer.pauseAfterPictures=pauseAfterPictures;consumer.seekStartUs=seekStartUs;consumer.suppressPresentation=isolationStage==2;presenter.resetMetrics();decoder.setConsumer(MediaConsumer::consume,&consumer);
    BufferedDemux demux(input,audioDecoder,resampler,pcm,video,audio,log,clockUs,external?0:30000,isolationStage==8,strictFixturePts,leanBuffer,seekStartUs);
    if(ok)ok=demux.start() && (seekStartUs>=0 || pcm.prebuffer(leanBuffer?3:isolationStage==8?24:6,isolationStage==8?5000000:2000000));
    int result=-1;bool cancelled=false;uint64_t cancelBegin=0;
    while(ok && (result=demux.next(packet))>0){
        AccessUnit units[8]{};unsigned count=0;ok=packet->size>0 && splitVp9(packet->data,packet->size,units,count) && count==1 && (packet->data[0]&0xf0)==0x80 && ((packet->data[0]&8)||(packet->data[0]&2)) && packet->pts!=AV_NOPTS_VALUE;
        if(ok){int64_t pts=av_rescale_q(packet->pts,input->streams[video]->time_base,AVRational{1,1000000});if(audioOnly){++videoPackets;uint64_t target=0;ok=pcm.start() && pcm.videoTarget(static_cast<uint64_t>(pts<0?0:pts),target);if(ok)++consumer.pictures;}
            else{ok=consumer.enqueue(pts-(seekStartUs>=0?seekStartUs:0));bool got=false;if(ok)ok=decoder.submit(packet->data,packet->size,static_cast<unsigned>(videoPackets++),got);}}
        av_packet_unref(packet);
        if(ok && cancelAfterPictures && consumer.pictures>=cancelAfterPictures){cancelled=true;cancelBegin=clockUs();ok=false;log("playback_cancel_requested pictures=%llu",(unsigned long long)consumer.pictures);break;}
    }
    if(consumer.requestedStop){cancelled=true;cancelBegin=clockUs();log("playback_controller_stop pictures=%llu",(unsigned long long)consumer.pictures);}
    log("media_demux_eof io_pos=%lld io_eof=%d io_error=%d packets=%llu",(long long)(io?avio_tell(io):-1),io?avio_feof(io):0,io?io->error:0,(unsigned long long)videoPackets);
    if(ok)ok=result==0;
    bool sourceOk=demux.finish(!ok,cancelInput,cancelContext);audioSamples=demux.audioSamples();ok=ok && sourceOk;
    bool got=false;if(ok && !audioOnly)ok=decoder.drain(got) && !consumer.count;
    const auto& timings=decoder.results();log("native_decode_timings calls=%llu flush_calls=%llu pictures=%llu total_us=%llu max_us=%llu over_16667us=%llu gate_wait_us=%llu",(unsigned long long)timings.calls,(unsigned long long)timings.flushCalls,(unsigned long long)timings.pictures,(unsigned long long)timings.totalUs,(unsigned long long)timings.maxUs,(unsigned long long)timings.over60,(unsigned long long)decoder.gateWaitUs());
    presenter.report(expectedWidth,expectedHeight);bool audioOk=pcm.finish(ok),decoderOk=decoder.close();
    ok=ok && (!pauseAfterPictures || consumer.pauseDone) && audioOk && decoderOk && consumer.pictures==expectedPictures && videoPackets==expectedPictures && audioSamples>static_cast<uint64_t>(expectedPictures)*800-6000 && audioSamples<static_cast<uint64_t>(expectedPictures)*800+6000;
    log("buffered_media_result ok=%d packets=%llu pictures=%llu audio_samples=%llu video_queue_end=%d software_video_decode=0",ok,(unsigned long long)videoPackets,(unsigned long long)consumer.pictures,(unsigned long long)audioSamples,result);
    reportAllocationAudit(log,"playback_end");log("isolation_playback_end stage=%u ok=%d",isolationStage,ok);
    swr_free(&resampler);avcodec_free_context(&audioDecoder);av_packet_free(&packet);av_frame_free(&frame);avformat_close_input(&input);
    if(io && !external){av_freep(&io->buffer);avio_context_free(&io);}else av_free(buffer);if(file)fclose(file);
    if(cancelled){if(intentionallyStopped)*intentionallyStopped=true;uint64_t elapsed=clockUs()-cancelBegin;bool cancelOk=sourceOk && audioOk && decoderOk && (cancelAfterPictures?consumer.pictures==cancelAfterPictures:consumer.requestedStop) && elapsed<5000000;
        log("buffered_cancel_result ok=%d pictures=%llu target=%u cleanup_us=%llu source_ok=%d audio_ok=%d decoder_ok=%d",cancelOk,(unsigned long long)consumer.pictures,cancelAfterPictures,(unsigned long long)elapsed,sourceOk,audioOk,decoderOk);return cancelOk;}
    return ok;
}
}
