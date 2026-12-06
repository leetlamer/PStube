#pragma once
#include "../../src/shared/live_hls.h"
#include <deque>
#include "live_timeline.h"
#include "live_adaptive.h"
#include "native_buffer_policy.h"
namespace pstube_native {
inline unsigned NativeSelectedLiveHeight=0;
inline int64_t NativeLivePositionUs=0,NativeLiveWatchedUs=0;
inline void nativeLiveAllocationReport(Log log,const char* label){
#ifdef PSTUBE_NATIVE_ALLOC_AUDIT
reportAllocationAudit(log,label);
#else
(void)log;(void)label;
#endif
}
// Keep a live edge instead of retaining a potentially multi-megabyte DVR manifest.
class NativeLivePlaylist {
    std::string line,headers,pending;std::deque<std::string> tail;uint64_t sequence=0,removed=0;size_t received=0;bool bad=false,ended=false;unsigned rejection=0;
    bool consume(){if(!line.empty() && line.back()=='\r')line.pop_back();
        if(line.compare(0,22,"#EXT-X-MEDIA-SEQUENCE:")==0){auto n=line.substr(22);if(n.empty() || n.find_first_not_of("0123456789")!=std::string::npos || n.size()>15)return false;sequence=strtoull(n.c_str(),nullptr,10);}
        else if(line.compare(0,8,"#EXTINF:")==0)pending=line+"\n";
        else if(line=="#EXT-X-ENDLIST")ended=true;
        else if(!line.empty() && line[0]!='#'){if(pending.empty())return false;tail.push_back(pending+line+"\n");pending.clear();if(tail.size()>8){tail.pop_front();++removed;}}
        else if(line=="#EXTM3U" || line.compare(0,22,"#EXT-X-TARGETDURATION:")==0 || line.compare(0,11,"#EXT-X-MAP:")==0 || line.compare(0,11,"#EXT-X-KEY:")==0 || line.compare(0,19,"#EXT-X-SESSION-KEY:")==0){if(headers.size()+line.size()>32768)return false;headers+=line+"\n";}
        else if(line=="#EXT-X-DISCONTINUITY"){removed+=tail.size();tail.clear();}
        else if(line.compare(0,17,"#EXT-X-BYTERANGE:")==0){rejection=1;return false;}
        line.clear();return true;}
public:
    static constexpr size_t WireLimit=16u*1024*1024;
    size_t wireBytes()const{return received;}unsigned rejectionCode()const{return rejection;}
    static size_t write(char* p,size_t a,size_t b,void* context){auto& self=*static_cast<NativeLivePlaylist*>(context);if(a && b>SIZE_MAX/a)return 0;size_t n=a*b;if(n>WireLimit-self.received)return 0;self.received+=n;for(size_t i=0;i<n;++i){if(p[i]=='\n'){if(!self.consume()){self.bad=true;return 0;}}else {if(self.line.size()>=16384){self.bad=true;return 0;}self.line+=p[i];}}return n;}
    bool finish(std::string& out){if(bad || (!line.empty() && !consume()) || tail.empty() || headers.compare(0,7,"#EXTM3U"))return false;out=headers+"#EXT-X-MEDIA-SEQUENCE:"+std::to_string(sequence+removed)+"\n";for(const auto& segment:tail)out+=segment;if(ended)out+="#EXT-X-ENDLIST\n";return true;}
};
}

namespace pstube_native {
// Bounded, cancellable HLS transport. Playlists/segments are consumed incrementally;
// signed media URLs never receive the account Authorization header.
class NativeHlsInput {
    DecoderApi& api;Log log;DirectVideoRangeCache ring;pthread_mutex_t mutex=PTHREAD_MUTEX_INITIALIZER;pthread_cond_t changed=PTHREAD_COND_INITIALIZER;pthread_t worker{};
    size_t head=0,count=0;const size_t capacity=size_t(nativeBufferProfile(NativeBufferLevel).liveMiB)*1024*1024;bool started=false,done=false,failed=false;std::string url,agent;LiveAdaptiveVideo adaptive;
    static void* entry(void* p){static_cast<NativeHlsInput*>(p)->work();return nullptr;}
    NativeHlsInput* audioReader=nullptr;
    void endStream(bool error){
        pthread_mutex_lock(&mutex);done=true;failed=error;pthread_cond_broadcast(&changed);pthread_mutex_unlock(&mutex);
    }
    static size_t write(char* bytes,size_t a,size_t b,void* p){
        auto& self=*static_cast<NativeHlsInput*>(p);
        if(a && b>SIZE_MAX/a)return 0;
        const size_t n=a*b;
        if(!self.enqueue(bytes,n))return 0;
        if(self.audioReader && !self.audioReader->enqueue(bytes,n))return 0;
        return n;
    }
    bool enqueue(char* bytes,size_t n){auto& self=*this;size_t left=n;
        while(left){pthread_mutex_lock(&self.mutex);while(self.count==self.capacity && !self.cancelled.load())pthread_cond_wait(&self.changed,&self.mutex);if(self.cancelled.load()){pthread_mutex_unlock(&self.mutex);return 0;}
            size_t at=(self.head+self.count)%self.capacity,take=std::min(left,std::min(self.capacity-self.count,self.capacity-at));memcpy(static_cast<char*>(self.ring.memory.address)+at,bytes,take);self.count+=take;bytes+=take;left-=take;pthread_cond_broadcast(&self.changed);pthread_mutex_unlock(&self.mutex);}return true;}
    void work(){uint64_t next=0;bool initial=true,ok=true;unsigned segments=0,retries=0;std::string initialization;
        while(!cancelled.load()){
            smarttube::Request request;request.httpGet=true;request.url=url;request.userAgent=agent;std::string body,error;smarttube::LiveHlsMediaInfo media;
            NativeLivePlaylist playlist;bool fetched=ytFetch(request,body,log,&cancelled,NativeLivePlaylist::WireLimit,NativeLivePlaylist::write,&playlist,25) && playlist.finish(body);log("native_live_playlist_compact ok=%d bytes=%zu wire_bytes=%zu rejected=%u",fetched,body.size(),playlist.wireBytes(),playlist.rejectionCode());
            if(!fetched || !smarttube::validateLiveHlsMedia(body,url,error,&media) || media.byteRanges){if(cancelled.load())break;if(++retries<4){sceKernelUsleep(200000);continue;}ok=false;log("native_live_playlist_failed fetched=%d byteranges=%d",fetched,media.byteRanges);break;}retries=0;
            if(initial){next=media.sequence+(media.segmentUrls.size()>3?media.segmentUrls.size()-3:0);initial=false;log("native_live_window segments=%zu target_seconds=%u fragmented=%d",media.segmentUrls.size(),media.targetSeconds,media.fragmented);}
            if(next<media.sequence){ok=false;log("native_live_window_gap missed=%llu",(unsigned long long)(media.sequence-next));break;}
            if(adaptive.url.empty() && !media.initialization.empty() && media.initialization!=initialization){request.url=media.initialization;std::string unused;if(!ytFetch(request,unused,log,&cancelled,4*1024*1024,write,this,60)){ok=false;break;}initialization=media.initialization;}
            for(size_t i=0;i<media.segmentUrls.size() && !cancelled.load();++i){uint64_t sequence=media.sequence+i;if(sequence<next)continue;request.url=media.segmentUrls[i];std::string unused;
                if(!adaptive.url.empty()){
                    std::string number;
                    if(!liveSegmentNumber(request.url,number) || media.targetSeconds+1<adaptive.seconds || adaptive.seconds+1<media.targetSeconds){
                        log("native_live_adaptive_mismatch segment_seconds=%u playlist_target=%u",adaptive.seconds,media.targetSeconds);ok=false;break;
                    }
                    request.url=adaptive.url+"&sq="+number;request.userAgent=adaptive.agent;
                }
                if(!ytFetch(request,unused,log,&cancelled,16*1024*1024,write,this,adaptive.url.empty()?60:12)){ok=false;break;}next=sequence+1;++segments;if(segments%10==0)log("native_live_segments count=%u",segments);}
            if(!ok || media.ended)break;unsigned wait=std::clamp(media.targetSeconds*5,2u,20u);for(unsigned i=0;i<wait && !cancelled.load();++i)sceKernelUsleep(100000);
        }
        endStream(!ok && !cancelled.load());if(audioReader)audioReader->endStream(!ok && !cancelled.load());log("native_live_network_end segments=%u failed=%d cancelled=%d",segments,!ok,cancelled.load());
    }
public:
    std::atomic<bool> cancelled{false};
    NativeHlsInput(DecoderApi& decoder,Log trace):api(decoder),log(trace),ring(api,log){}
    bool shareWith(NativeHlsInput& reader){
        if(started || !reader.ring.open(reader.capacity))return false;
        audioReader=&reader;
        return true;
    }
    bool start(const std::string& source,const std::string& userAgent,const LiveAdaptiveVideo& video={}){adaptive=video;if(source.compare(0,8,"https://") || !ring.open(capacity))return false;log("live_buffer_profile level=%s ring_bytes=%zu",nativeBufferProfile(NativeBufferLevel).name,capacity);url=source;agent=userAgent;pthread_attr_t attr;int rc=pthread_attr_init(&attr);if(rc)return false;rc=pthread_attr_setstacksize(&attr,1024*1024);if(!rc)rc=pthread_create(&worker,&attr,entry,this);pthread_attr_destroy(&attr);started=rc==0;return started;}
    static int read(void* p,uint8_t* bytes,int size){if(size<=0)return AVERROR(EINVAL);auto& self=*static_cast<NativeHlsInput*>(p);pthread_mutex_lock(&self.mutex);while(!self.count && !self.done && !self.cancelled.load())pthread_cond_wait(&self.changed,&self.mutex);
        size_t n=std::min(size_t(size),std::min(self.count,self.capacity-self.head));if(n){memcpy(bytes,static_cast<char*>(self.ring.memory.address)+self.head,n);self.head=(self.head+n)%self.capacity;self.count-=n;}bool bad=self.failed;pthread_cond_broadcast(&self.changed);pthread_mutex_unlock(&self.mutex);return n?int(n):bad?AVERROR(EIO):AVERROR_EOF;}
    void cancel(){cancelled=true;pthread_mutex_lock(&mutex);pthread_cond_broadcast(&changed);pthread_mutex_unlock(&mutex);}
    void finish(){cancel();if(started){pthread_join(worker,nullptr);started=false;}}
    ~NativeHlsInput(){finish();pthread_cond_destroy(&changed);pthread_mutex_destroy(&mutex);}
};
class NativeLiveDecoder {
    DecoderApi& api;NativeHlsInput& input;MediaPcm& audio;Log log;DirectVideoRangeCache pictures;pthread_mutex_t mutex=PTHREAD_MUTEX_INITIALIZER;pthread_t worker{};bool started=false;
    static constexpr unsigned Slots=24;unsigned MaxWidth=1280,MaxHeight=720,capacity=24;size_t SlotBytes=1280u*720*3/2;
    std::atomic<int64_t>* audioAnchor=nullptr;AVCodecContext* preparedVideo=nullptr;unsigned mode=0;unsigned head=0,count=0;int64_t pts[Slots]{};unsigned widths[Slots]{},heights[Slots]{};
    static void* entry(void* p){static_cast<NativeLiveDecoder*>(p)->work();return nullptr;}
    bool put(const AVFrame& f,int64_t stamp){const bool tenBit=f.format==AV_PIX_FMT_YUV420P10LE;const int word=tenBit?2:1;if(f.width<2 || f.width>int(MaxWidth) || f.height<2 || f.height>int(MaxHeight) || (f.width&1) || (f.height&1) || (!tenBit && f.format!=AV_PIX_FMT_YUV420P) || !f.data[0] || !f.data[1] || !f.data[2] || f.linesize[0]<f.width*word || f.linesize[1]<f.width*word/2 || f.linesize[2]<f.width*word/2)return false;
        for(;;){if(cancelled.load())return false;pthread_mutex_lock(&mutex);
            if(count<capacity){unsigned at=(head+count)%capacity;auto* dest=static_cast<uint8_t*>(pictures.memory.address)+at*SlotBytes;pthread_mutex_unlock(&mutex);
                size_t ybytes=size_t(f.width)*f.height;
                if(tenBit){
                    for(int y=0;y<f.height;++y){
                        auto* row=reinterpret_cast<const uint16_t*>(f.data[0]+size_t(y)*f.linesize[0]);
                        for(int x=0;x<f.width;++x)dest[size_t(y)*f.width+x]=uint8_t(row[x]>>2);
                    }
                    for(int y=0;y<f.height/2;++y){
                        auto* u=reinterpret_cast<const uint16_t*>(f.data[1]+size_t(y)*f.linesize[1]);
                        auto* v=reinterpret_cast<const uint16_t*>(f.data[2]+size_t(y)*f.linesize[2]);
                        auto* row=dest+ybytes+size_t(y)*f.width;
                        for(int x=0;x<f.width/2;++x){row[2*x]=uint8_t(u[x]>>2);row[2*x+1]=uint8_t(v[x]>>2);}
                    }
                }else{
                for(int y=0;y<f.height;++y)memcpy(dest+size_t(y)*f.width,f.data[0]+size_t(y)*f.linesize[0],f.width);
                for(int y=0;y<f.height/2;++y)for(int x=0;x<f.width/2;++x){dest[ybytes+size_t(y)*f.width+x*2]=f.data[1][size_t(y)*f.linesize[1]+x];dest[ybytes+size_t(y)*f.width+x*2+1]=f.data[2][size_t(y)*f.linesize[2]+x];}
                }
                pthread_mutex_lock(&mutex);pts[at]=stamp;widths[at]=f.width;heights[at]=f.height;++count;pthread_mutex_unlock(&mutex);return true;}pthread_mutex_unlock(&mutex);sceKernelUsleep(1000);}
    }
    void work(){AVFormatContext* format=avformat_alloc_context();auto* bytes=static_cast<uint8_t*>(av_malloc(65536));AVIOContext* io=bytes?avio_alloc_context(bytes,65536,0,&input,NativeHlsInput::read,nullptr,nullptr):nullptr;AVPacket* packet=av_packet_alloc();AVFrame* frame=av_frame_alloc();AVCodecContext* video=nullptr,*sound=nullptr;SwrContext* resampler=nullptr;bool ok=format && io && packet && frame;int vi=-1,ai=-1;
        if(ok){format->pb=io;format->flags|=AVFMT_FLAG_CUSTOM_IO;format->probesize=512*1024;format->max_analyze_duration=3000000;int rc=avformat_open_input(&format,nullptr,nullptr,nullptr);log("native_live_demux_open mode=%u rc=%d",mode,rc);if(rc>=0)rc=avformat_find_stream_info(format,nullptr);log("native_live_demux rc=%d",rc);ok=rc>=0;}
        auto open=[&](int track,AVCodecID expected,int threads){
            if(track<0){log("native_live_codec_missing expected=%d track=%d",int(expected),track);return static_cast<AVCodecContext*>(nullptr);}
            auto* params=format->streams[track]->codecpar;auto* codec=avcodec_find_decoder(expected);
            log("native_live_codec_parameters track=%d actual=%d expected=%d decoder_found=%d width=%d height=%d format=%d",track,int(params->codec_id),int(expected),codec!=nullptr,params->width,params->height,params->format);
            if(params->codec_id!=expected || !codec)return static_cast<AVCodecContext*>(nullptr);
            auto* ctx=expected==videoCodec?preparedVideo:avcodec_alloc_context3(codec);if(expected==videoCodec)preparedVideo=nullptr;if(!ctx){log("native_live_codec_open expected=%d allocation_failed=1 errno=%d",int(expected),errno);nativeLiveAllocationReport(log,"live_codec_context_failed");return ctx;}
            int rc=avcodec_parameters_to_context(ctx,params);ctx->thread_count=threads;ctx->thread_type=expected==videoCodec?FF_THREAD_FRAME|FF_THREAD_SLICE:0;ctx->max_pixels=int64_t(MaxWidth+32)*(MaxHeight+32);
            if(rc>=0)rc=avcodec_open2(ctx,codec,nullptr);
            log("native_live_codec_open codec=%d rc=%d threads=%d width=%d height=%d",int(expected),rc,threads,ctx->width,ctx->height);
            if(rc<0)avcodec_free_context(&ctx);return ctx;
        };
        if(ok){for(unsigned i=0;i<format->nb_streams;++i){auto* params=format->streams[i]->codecpar;log("native_live_stream index=%u type=%d codec=%d width=%d height=%d",i,int(params->codec_type),int(params->codec_id),params->width,params->height);if(params->codec_type==AVMEDIA_TYPE_VIDEO && params->codec_id==videoCodec && vi<0)vi=int(i);if(params->codec_type==AVMEDIA_TYPE_AUDIO && params->codec_id==AV_CODEC_ID_AAC && ai<0)ai=int(i);}
            if(mode!=2)video=open(vi,videoCodec,MaxHeight>720?6:2);if(mode!=1)sound=open(ai,AV_CODEC_ID_AAC,1);
            ok=(mode==2 || (video && video->width<=int(MaxWidth) && video->height<=int(MaxHeight))) && (mode==1 || sound);if(mode==2)vi=-1;if(mode==1)ai=-1;log("native_live_tracks mode=%u video=%d audio=%d",mode,video!=nullptr,sound!=nullptr);}
        if(ok && sound){AVChannelLayout stereo=AV_CHANNEL_LAYOUT_STEREO;ok=swr_alloc_set_opts2(&resampler,&stereo,AV_SAMPLE_FMT_S16,48000,&sound->ch_layout,sound->sample_fmt,sound->sample_rate,0,nullptr)>=0 && swr_init(resampler)>=0;}
        unsigned packetErrors=0;uint64_t preparedSamples=0;int64_t lastPts=-1,nextAudioPts=LivePtsUnset,audioPtsBias=LivePtsUnset;auto drain=[&](AVCodecContext* codec,bool isAudio){for(;;){if(cancelled.load())return false;int rc=avcodec_receive_frame(codec,frame);if(rc==AVERROR(EAGAIN) || rc==AVERROR_EOF)return true;if(rc<0){log("native_live_receive_failed audio=%d rc=%d",isAudio,rc);if(rc==AVERROR_INVALIDDATA && ++packetErrors<=120)return true;return false;}int64_t stamp=frame->best_effort_timestamp==AV_NOPTS_VALUE?LivePtsUnset:av_rescale_q(frame->best_effort_timestamp,format->streams[isAudio?ai:vi]->time_base,AVRational{1,1000000});bool valid=true;
                if(isAudio){if(stamp==LivePtsUnset)stamp=nextAudioPts;if(stamp!=LivePtsUnset && sound->sample_rate>0)nextAudioPts=stamp+av_rescale_q(frame->nb_samples,AVRational{1,sound->sample_rate},AVRational{1,1000000});alignas(256) int16_t pcm[16384];uint8_t* out[]={reinterpret_cast<uint8_t*>(pcm)};int samples=swr_convert(resampler,out,8192,const_cast<const uint8_t**>(frame->extended_data),frame->nb_samples);if(stamp==LivePtsUnset){av_frame_unref(frame);continue;}if(samples<0 || samples>8192 || stamp==LivePtsUnset)valid=false;else{unsigned trim=0;if(audioAnchor){while(audioAnchor->load()==LivePtsUnset && mode==2 && !cancelled.load())sceKernelUsleep(1000);auto anchor=audioAnchor->load();if(anchor==LivePtsUnset){av_frame_unref(frame);continue;}stamp=liveUnwrapPts(stamp,anchor);if(audioPtsBias==LivePtsUnset){audioPtsBias=(stamp-anchor>30000000 || anchor-stamp>30000000)?anchor-stamp:0;log("native_live_audio_timeline bias_us=%lld packed_audio_rebased=%d",(long long)audioPtsBias,audioPtsBias!=0);}stamp+=audioPtsBias;trim=liveAudioTrim(stamp,anchor,unsigned(samples));}if(valid && trim<unsigned(samples)){stamp+=int64_t(trim)*1000000/48000;if(audioOrigin.load()<0){audioOrigin=stamp;log("native_live_first_audio pts_us=%lld trimmed_samples=%u",(long long)stamp,trim);}valid=audio.write(pcm+trim*2,unsigned(samples)-trim);preparedSamples+=unsigned(samples)-trim;if(valid && preparedSamples>=1024)audioPrepared=true;if(valid && !deferAudioStart && !audioStarted.load() && audioPrepared.load()){valid=audio.start();audioStarted=valid;}}}}
                else{if(stamp==LivePtsUnset){if(lastPts<0){av_frame_unref(frame);continue;}stamp=lastPts+33367;}auto anchor=firstVideoStamp.load();if(anchor==LivePtsUnset){stamp=liveWrappedPts(stamp);firstVideoStamp=stamp;log("native_live_first_video pts_us=%lld format=%d width=%d height=%d",(long long)stamp,frame->format,frame->width,frame->height);}else stamp=liveUnwrapPts(stamp,anchor);lastPts=stamp;valid=put(*frame,stamp);if(!valid && !cancelled.load())log("native_live_frame_rejected format=%d width=%d height=%d",frame->format,frame->width,frame->height);}av_frame_unref(frame);if(!valid)return false;packetErrors=0;}};
        int rc=0;while(ok && !cancelled.load() && (rc=av_read_frame(format,packet))>=0){auto* ctx=packet->stream_index==vi?video:packet->stream_index==ai?sound:nullptr;if(ctx){int sent=avcodec_send_packet(ctx,packet);if(sent==AVERROR(EAGAIN)){ok=drain(ctx,ctx==sound);if(ok)sent=avcodec_send_packet(ctx,packet);}if(sent<0){log("native_live_send_failed audio=%d rc=%d packet_bytes=%d",ctx==sound,sent,packet->size);if(sent==AVERROR_INVALIDDATA && ++packetErrors<=120){av_packet_unref(packet);continue;}}ok=ok && sent>=0 && drain(ctx,ctx==sound);}av_packet_unref(packet);}
        if(ok && !cancelled.load() && rc==AVERROR_EOF){if(sound)ok=avcodec_send_packet(sound,nullptr)>=0 && drain(sound,true);if(ok && video)ok=avcodec_send_packet(video,nullptr)>=0 && drain(video,false);}if(ok && !cancelled.load() && rc!=AVERROR_EOF){log("native_live_read_failed mode=%u rc=%d",mode,rc);ok=false;}failed=!ok && !cancelled.load();swr_free(&resampler);av_frame_free(&frame);av_packet_free(&packet);avcodec_free_context(&sound);avcodec_free_context(&video);avformat_close_input(&format);if(io){av_freep(&io->buffer);avio_context_free(&io);}else av_free(bytes);done=true;log("native_live_decoder_end failed=%d cancelled=%d",failed.load(),cancelled.load());
    }
public:
    bool deferAudioStart=false;std::atomic<bool> cancelled{false},done{false},failed{false},audioStarted{false},audioPrepared{false};std::atomic<int64_t> audioOrigin{-1},firstVideoStamp{LivePtsUnset};
    void setAudioAnchor(std::atomic<int64_t>* anchor){audioAnchor=anchor;}
    NativeLiveDecoder(DecoderApi& decoder,NativeHlsInput& source,MediaPcm& sink,Log trace,unsigned tracks=0):api(decoder),input(source),audio(sink),log(trace),pictures(api,log),mode(tracks){}
    AVCodecID videoCodec=AV_CODEC_ID_H264;
    bool configureResolution(unsigned width,unsigned height){if(started || !width || !height || width>3840 || height>2160 || (width&1) || (height&1))return false;MaxWidth=width;MaxHeight=height;capacity=height>1080?8:height>720?12:24;SlotBytes=(size_t(width)*height*3/2+0x3fff)&~size_t(0x3fff);return true;}
    bool start(){if(mode>2 || (mode!=2 && !pictures.open((capacity*SlotBytes+0x3fff)&~size_t(0x3fff))))return false;if(mode!=2){auto* codec=avcodec_find_decoder(videoCodec);preparedVideo=codec?avcodec_alloc_context3(codec):nullptr;log("native_live_codec_prepare owner=ui decoder_found=%d allocated=%d errno=%d",codec!=nullptr,preparedVideo!=nullptr,errno);if(!preparedVideo){nativeLiveAllocationReport(log,"live_codec_prepare_failed");return false;}}pthread_attr_t attr;int rc=pthread_attr_init(&attr);if(rc)return false;rc=pthread_attr_setstacksize(&attr,2*1024*1024);if(!rc)rc=pthread_create(&worker,&attr,entry,this);pthread_attr_destroy(&attr);started=rc==0;return started;}
    bool front(SceVideodec2OutputInfo& out,int64_t& stamp){pthread_mutex_lock(&mutex);bool ready=count>0;if(ready){out={};out.size=sizeof(out);out.valid=1;out.width=widths[head];out.height=heights[head];out.pitch=out.pitch_bytes=out.width;out.buffer=static_cast<uint8_t*>(pictures.memory.address)+head*SlotBytes;out.buffer_size=size_t(out.width)*out.height*3/2;stamp=pts[head];}pthread_mutex_unlock(&mutex);return ready;}
    void pop(){pthread_mutex_lock(&mutex);if(count){head=(head+1)%capacity;--count;}pthread_mutex_unlock(&mutex);}
    void finish(){cancelled=true;audio.cancel();input.cancel();if(started){pthread_join(worker,nullptr);started=false;}}
    ~NativeLiveDecoder(){finish();avcodec_free_context(&preparedVideo);pthread_mutex_destroy(&mutex);}
};
template<class Presenter,class Audio=MediaPcm> inline bool playNativeLive(DecoderApi& api,Presenter& presenter,const YouTubeSelection& source,Log log,uint64_t (*clockUs)(),int& action,const std::string* preparedMaster=nullptr,bool* adaptiveAttempted=nullptr){
    if(adaptiveAttempted)*adaptiveAttempted=false;
    action=0;NativeSelectedLiveHeight=0;NativeLivePositionUs=NativeLiveWatchedUs=0;
#ifdef PSTUBE_NATIVE_ALLOC_AUDIT
    // Declare before decoder objects: all FFmpeg workers must join/free before unmap.
    struct LivePoolScope{DecoderApi& api;Log log;DirectVideoRangeCache memory;bool bound=false;LivePoolScope(DecoderApi& a,Log l):api(a),log(l),memory(a,l){}bool open(){if(liveAllocationPool.isActive()){log("native_live_allocator reused_process_pool=1");return true;}bound=memory.open(LiveAllocationPool::Bytes) && liveAllocationPool.bind(memory.memory.address);log("native_live_allocator bound=%d bytes=%zu",bound,LiveAllocationPool::Bytes);return bound;}~LivePoolScope(){reportAllocationAudit(log,"live_decoder");log("native_live_allocator_end live=%u peak=%u recovered=%u invalid=%u",liveAllocationPool.live,liveAllocationPool.peak,liveAllocationPool.recoveries,liveAllocationPool.invalid);if(bound && !liveAllocationPool.unbind()){log("native_live_allocator_retained live_ownership=1");memory.memory.address=nullptr;memory.memory.offset=-1;}}} pool(api,log);
    if(!pool.open()){NativePlaybackError="Live decoder memory could not be allocated";return false;}
#endif
    smarttube::Request request;request.httpGet=true;request.url=source.liveUrl;request.userAgent=source.agent;std::string master,error;smarttube::LiveHlsVariant variant;smarttube::LiveHlsDiagnostics diagnostic;
    bool ok=(preparedMaster && !preparedMaster->empty() ? true : ytFetch(request,master,log,nullptr,smarttube::LiveHlsMediaLimit,nullptr,nullptr,10)) && smarttube::selectLiveHls(preparedMaster && !preparedMaster->empty()?*preparedMaster:master,request.url,source.height>0?unsigned(source.height):2160,60,variant,error,&diagnostic,"original",true);
    log("native_live_selection ok=%d variants=%u accepted=%u height=%u fps=%u external_audio=%d",ok,diagnostic.variants,diagnostic.accepted,variant.height,variant.fps,!variant.audioUrl.empty());
    if(!ok){NativePlaybackError=error.empty()?"Unable to load live broadcast manifest":error;return false;}
    LiveAdaptiveVideo adaptive;
    const unsigned playlistEdge=std::min(variant.width,variant.height);
    if(source.adaptiveLive.quality()>playlistEdge && source.adaptiveLive.quality()<=unsigned(source.height)){
        adaptive=source.adaptiveLive;if(adaptiveAttempted)*adaptiveAttempted=true;
        if(variant.audioUrl.empty())variant.audioUrl=variant.url;
        variant.width=adaptive.width;variant.height=adaptive.height;variant.fps=adaptive.fps;variant.vp9=adaptive.vp9;variant.hevc=false;
    }
    log("native_live_source playlist_edge=%u adaptive_offered=%u adaptive_selected=%d",playlistEdge,source.adaptiveLive.quality(),!adaptive.url.empty());
    NativeSelectedLiveHeight=std::min(variant.width,variant.height);
    // With grouped fMP4 samples, a single demux worker can fill the frame queue
    // before reaching AAC. Independent readers share one bounded network transfer.
    const bool shareMuxed=(variant.vp9 || variant.hevc) && variant.audioUrl.empty();
    const bool separate=shareMuxed || !variant.audioUrl.empty();
    NativeHlsInput audioInput(api,log),input(api,log);Audio audio(log,clockUs);audio.configureSampleClock(true);audio.configureCapacity(64);NativeLiveDecoder decoder(api,input,audio,log,separate?1:0),audioDecoder(api,audioInput,audio,log,2);auto& audioTrack=separate?audioDecoder:decoder;audioTrack.deferAudioStart=true;audioTrack.setAudioAnchor(&decoder.firstVideoStamp);
    presenter.resetMetrics();presenter.configurePlayerUi(true,0,variant.height,variant.fps?variant.fps:30,0);presenter.setBetaDuration(0);presenter.updateBetaVideo(source.metadata);presenter.setLiveVideo(true,variant.vp9,variant.hevc);
    decoder.videoCodec=variant.hevc?AV_CODEC_ID_HEVC:variant.vp9?AV_CODEC_ID_VP9:AV_CODEC_ID_H264;
    for(const auto& detail:diagnostic.details)log("native_live_variant %s",detail.c_str());
    ok=decoder.configureResolution(variant.width?variant.width:1920,variant.height?variant.height:1080) && audio.open() && (!shareMuxed || input.shareWith(audioInput)) && input.start(variant.url,source.agent,adaptive) && (variant.audioUrl.empty() || audioInput.start(variant.audioUrl,source.agent)) && decoder.start() && (!separate || audioDecoder.start());uint64_t displayed=0,dropped=0,polls=0,lastSyncLog=0,deadline=clockUs()+20000000;bool stopped=false;
    while(ok){if(clockUs()>deadline){ok=false;break;}SceVideodec2OutputInfo picture{};int64_t stamp=0;bool ready=decoder.front(picture,stamp);
        if(MediaControlPoll && audioTrack.audioStarted.load()){uint64_t pollStart=clockUs();int result=MediaControlPoll(MediaControlContext,audio,log,polls++);deadline+=clockUs()-pollStart;if(result){action=result;stopped=result>0;ok=result>0;break;}}
        else if(NativeReadMenu){uint32_t keys=0;if(!NativeReadMenu(NativeReadMenuContext,keys)){ok=false;break;}if(keys&(PS5_PAD_BUTTON_CIRCLE|PS5_PAD_BUTTON_OPTIONS)){action=1;stopped=true;break;}}
        if(audioTrack.failed.load() && !audioTrack.audioPrepared.load()){ok=false;break;}
        if(ready && audioTrack.audioPrepared.load() && !audioTrack.audioStarted.load() && stamp<audioTrack.audioOrigin.load()){decoder.pop();++dropped;continue;}
        if(ready && audioTrack.audioPrepared.load() && !audioTrack.audioStarted.load()){log("native_live_sync_start video_pts_us=%lld audio_pts_us=%lld delta_us=%lld",(long long)stamp,(long long)audioTrack.audioOrigin.load(),(long long)(stamp-audioTrack.audioOrigin.load()));ok=audio.start();audioTrack.audioStarted=ok;log("native_live_audio_gate video_ready=1 started=%d",ok);if(!ok)break;}
        if(!ready || !audioTrack.audioStarted.load()){if(decoder.done.load()){ok=displayed>0 && !decoder.failed.load() && adaptive.url.empty();break;}if(clockUs()>deadline){ok=false;break;}sceKernelUsleep(1000);continue;}
        int64_t origin=audioTrack.audioOrigin.load();if(origin<0 || stamp<origin){decoder.pop();continue;}uint64_t relative=uint64_t(stamp-origin),media=0;
        bool haveClock=audio.clockSnapshot(media);if(!haveClock){if(clockUs()>deadline || audio.unhealthy()){ok=false;break;}sceKernelUsleep(1000);continue;}
        if(relative+150000<media){decoder.pop();++dropped;continue;}
        if(media<relative){if(clockUs()-lastSyncLog>2000000){lastSyncLog=clockUs();log("native_live_sync_wait relative_us=%llu audio_us=%llu",(unsigned long long)relative,(unsigned long long)media);}sceKernelUsleep(1000);continue;}
        presenter.setPlayerTime(int64_t(relative));presenter.setTarget(clockUs());ok=presenter.frame(picture);decoder.pop();if(ok){
            int64_t position=int64_t(relative),delta=position-NativeLivePositionUs;
            if(displayed && delta>0 && delta<=1000000)NativeLiveWatchedUs+=delta;
            NativeLivePositionUs=position;++displayed;deadline=clockUs()+20000000;
        }
    }
    audioInput.cancel();input.cancel();decoder.finish();if(separate)audioDecoder.finish();input.finish();audioInput.finish();bool closed=audio.finish(false);presenter.setLiveVideo(false);log("native_live_playback_result ok=%d stopped=%d pictures=%llu dropped_late=%llu action=%d",ok,stopped,(unsigned long long)displayed,(unsigned long long)dropped,action);if(!ok)NativePlaybackError="Live playback interrupted. Select the broadcast again to reconnect.";return ok && closed && (displayed || stopped);
}
}
