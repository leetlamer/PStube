#pragma once
namespace pstube_native {
struct CapturedFileInput {
    FILE* file=nullptr; AVIOContext* io=nullptr;
    void close(AVFormatContext*& format){avformat_close_input(&format);if(io){av_freep(&io->buffer);avio_context_free(&io);}if(file){fclose(file);file=nullptr;}}
    bool open(AVFormatContext*& format,const char* path,Log log){
        file=fopen(path,"rb");if(!file){log("captured_file_open ok=0 errno=%d path=%s",errno,path);return false;}
        auto* bytes=static_cast<uint8_t*>(av_malloc(65536));io=bytes?avio_alloc_context(bytes,65536,0,file,mediaRead,nullptr,mediaSeek):nullptr;
        if(!io && bytes)av_free(bytes);format=io?avformat_alloc_context():nullptr;
        if(!format){log("captured_file_context ok=0");close(format);return false;}
        format->pb=io;format->flags|=AVFMT_FLAG_CUSTOM_IO;
        const AVInputFormat* demuxer=av_find_input_format("ivf");if(!demuxer){log("captured_file_ivf_demuxer_missing=1");close(format);return false;}
        int rc=avformat_open_input(&format,nullptr,demuxer,nullptr);
        log("captured_file_demux rc=%d custom_io=1 path=%s",rc,path);
        if(rc<0){close(format);return false;}return true;
    }
};
inline bool replayCapturedCase(DecoderApi& api,NativePresenter& presenter,Log log,uint64_t (*clockUs)(),const char* path,unsigned capture,unsigned pipeline,unsigned fps,bool (*stopRequested)(void*),void* stopContext,bool& cancelled){
    cancelled=false;NativePacketArena arena(api,log);if(!arena.open())return false;
    CapturedFileInput input;AVFormatContext* format=nullptr;AVPacket* packet=av_packet_alloc();int track=-1;unsigned visible=0,packets=0,w=0,h=0;uint64_t encodedBytes=32;int64_t last=-1;bool ok=packet && input.open(format,path,log);
    if(ok){track=av_find_best_stream(format,AVMEDIA_TYPE_VIDEO,-1,-1,nullptr,0);ok=track>=0 && format->streams[track]->codecpar->codec_id==AV_CODEC_ID_VP9;if(ok){w=format->streams[track]->codecpar->width;h=format->streams[track]->codecpar->height;ok=w && h && w<=3840 && h<=2160 && !(w&1) && !(h&1);}}
    while(ok){int rc=av_read_frame(format,packet);if(rc<0){ok=rc==AVERROR_EOF;break;}if(packet->stream_index==track){AccessUnit units[8]{};unsigned n=0,shown=0;encodedBytes+=12+static_cast<unsigned>(packet->size>0?packet->size:0);ok=encodedBytes<=128u*1024*1024 && packet->size>0 && packet->size<=2*1024*1024 && splitVp9(packet->data,packet->size,units,n);for(unsigned i=0;ok && i<n;++i){bool isShown=false;ok=vp9Shown(units[i],isShown);shown+=isShown;}
            if(!packets)ok=ok && n && (units[0].bytes[0]&0xfc)==0x80;
            int64_t pts=packet->pts==AV_NOPTS_VALUE?-1:av_rescale_q(packet->pts,format->streams[track]->time_base,AVRational{1,1000000});ok=ok && shown<=1 && (!shown || (pts>=0 && pts>last));if(shown){++visible;last=pts;}if(++packets>20000)ok=false;}av_packet_unref(packet);}
    ok=ok && visible>=6 && visible<=PictureAudit::Limit && fps>0 && fps<=60;input.close(format);
    log("captured_replay_preflight capture=%u pipeline=%u ok=%d packets=%u visible=%u width=%u height=%u",capture,pipeline,ok,packets,visible,w,h);
    if(ok)ok=input.open(format,path,log);if(ok){track=av_find_best_stream(format,AVMEDIA_TYPE_VIDEO,-1,-1,nullptr,0);ok=track>=0;}
    {
        HttpRangeReader unusedTransport(log,1);VideoPacketStream stream(api,log,unusedTransport,format,packet,track,clockUs);PictureAudit audit(api,log);audit.setBestEffort();
        DecodeAhead decoded(api,stream,log,clockUs,w,h,visible);YouTubeMotionSink sink(presenter,log,clockUs);
        if(ok)ok=audit.open(w,h,visible,128) && stream.configureBuffer(128,2u*1024*1024) && stream.open() && decoded.setGuardedOutput(true) && decoded.setCacheTransfers(true) && decoded.setNativePipeline(pipeline) && decoded.setProgressiveOptimization(false) && decoded.configureBuffer(8,std::min(6u,visible));
        decoded.setAudit(&audit);presenter.resetMetrics();
        if(ok)ok=decoded.open() && stream.start() && stream.prebuffer(std::min(96u,visible)) && decoded.start() && decoded.prebuffer();
        while(ok && sink.displayed<visible){if(stopRequested && stopRequested(stopContext)){cancelled=true;break;}SceVideodec2OutputInfo picture{};int64_t pts=-1;if(!decoded.front(picture,pts)){ok=false;break;}sink.shown=true;sink.pending=true;sink.pts=pts;ok=YouTubeMotionSink::consume(&sink,picture);decoded.pop();}
        bool decodedOk=cancelled?decoded.finishCancelled():decoded.finish(ok);bool streamOk=stream.finish();ok=ok && decodedOk && streamOk && (cancelled || sink.displayed==visible);bool released=decoded.close();bool streamClosed=stream.close();
#ifdef PSTUBE_HTTP_HOST
        const char* root="/tmp/";
#else
        const char* root="/data/";
#endif
        char samples[160];snprintf(samples,sizeof(samples),"%spstube-react-native-v200-replay-%03u-p%u-pictures.bin",root,capture,pipeline);bool saved=audit.saveSamples(samples);bool auditClosed=audit.close();ok=ok && released && streamClosed && auditClosed;
        presenter.report(w,h);log("captured_replay_result capture=%u pipeline=%u ok=%d cancelled=%d expected=%u displayed=%llu first_pts_us=%lld last_pts_us=%lld samples_saved=%d no_network=1 no_audio=1",capture,pipeline,ok,cancelled,visible,(unsigned long long)sink.displayed,(long long)sink.firstPts,(long long)sink.lastPts,saved);
    }
    av_packet_free(&packet);input.close(format);bool arenaClosed=arena.close();return ok && arenaClosed;
}
#ifndef PSTUBE_HTTP_HOST
inline bool runCapturedReplayComparison(DecoderApi& api,NativePresenter& presenter,NativeControls& controls,Log log,uint64_t (*clockUs)()){
    bool allOk=true;presenter.configurePlayerUi(false,0,0,0,0);presenter.setParallelPresentation(true);presenter.setPrepareBeforeDeadline(true);presenter.setMotionReference(false,false);
    auto stop=[](void* context){uint32_t buttons=0;return !static_cast<NativeControls*>(context)->readMenu(buttons) || (buttons&(PS5_PAD_BUTTON_CIRCLE|PS5_PAD_BUTTON_OPTIONS));};
    for(unsigned capture:{2u,4u})for(unsigned pipeline:{4u,1u}){char path[160];snprintf(path,sizeof(path),"/data/pstube-react-native-v139-audit-%03u-ZZYuIgDB32o-source.ivf",capture);if(!presenter.replayBanner(capture,pipeline))return false;for(unsigned i=0;i<200;++i){if(stop(&controls))return allOk;sceKernelUsleep(5000);}bool cancelled=false;bool ok=replayCapturedCase(api,presenter,log,clockUs,path,capture,pipeline,60,stop,&controls,cancelled);allOk=ok && allOk;if(cancelled)return allOk;}
    presenter.setPrepareBeforeDeadline(false);return allOk;
}
#endif
}
