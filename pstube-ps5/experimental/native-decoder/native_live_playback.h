#pragma once
#include "../../src/shared/live_hls.h"
#include <deque>
namespace pstube_native {
// Keep a live edge instead of retaining a potentially multi-megabyte DVR manifest.
class NativeLivePlaylist {
    std::string line,headers,pending;std::deque<std::string> tail;uint64_t sequence=0,removed=0;size_t received=0;bool bad=false,ended=false;
    bool consume(){if(!line.empty() && line.back()=='\r')line.pop_back();
        if(line.compare(0,22,"#EXT-X-MEDIA-SEQUENCE:")==0){auto n=line.substr(22);if(n.empty() || n.find_first_not_of("0123456789")!=std::string::npos || n.size()>15)return false;sequence=strtoull(n.c_str(),nullptr,10);}
        else if(line.compare(0,8,"#EXTINF:")==0)pending=line+"\n";
        else if(line=="#EXT-X-ENDLIST")ended=true;
        else if(!line.empty() && line[0]!='#'){if(pending.empty())return false;tail.push_back(pending+line+"\n");pending.clear();if(tail.size()>8){tail.pop_front();++removed;}}
        else if(line=="#EXTM3U" || line.compare(0,22,"#EXT-X-TARGETDURATION:")==0 || line.compare(0,11,"#EXT-X-MAP:")==0 || line.compare(0,11,"#EXT-X-KEY:")==0 || line.compare(0,19,"#EXT-X-SESSION-KEY:")==0){if(headers.size()+line.size()>32768)return false;headers+=line+"\n";}
        else if(line.compare(0,17,"#EXT-X-BYTERANGE:")==0 || line=="#EXT-X-DISCONTINUITY")return false;
        line.clear();return true;}
public:
    static size_t write(char* p,size_t a,size_t b,void* context){auto& self=*static_cast<NativeLivePlaylist*>(context);if(a && b>SIZE_MAX/a)return 0;size_t n=a*b;if(n>smarttube::LiveHlsMediaLimit-self.received)return 0;self.received+=n;for(size_t i=0;i<n;++i){if(p[i]=='\n'){if(!self.consume()){self.bad=true;return 0;}}else {if(self.line.size()>=16384){self.bad=true;return 0;}self.line+=p[i];}}return n;}
    bool finish(std::string& out){if(bad || (!line.empty() && !consume()) || tail.empty() || headers.compare(0,7,"#EXTM3U"))return false;out=headers+"#EXT-X-MEDIA-SEQUENCE:"+std::to_string(sequence+removed)+"\n";for(const auto& segment:tail)out+=segment;if(ended)out+="#EXT-X-ENDLIST\n";return true;}
};
}

namespace pstube_native {
// Bounded, cancellable HLS transport. Playlists/segments are consumed incrementally;
// signed media URLs never receive the account Authorization header.
class NativeHlsInput {
    DecoderApi& api;Log log;DirectVideoRangeCache ring;pthread_mutex_t mutex=PTHREAD_MUTEX_INITIALIZER;pthread_cond_t changed=PTHREAD_COND_INITIALIZER;pthread_t worker{};
    size_t head=0,count=0;static constexpr size_t Capacity=8*1024*1024;bool started=false,done=false,failed=false;std::string url,agent;
    static void* entry(void* p){static_cast<NativeHlsInput*>(p)->work();return nullptr;}
    static size_t write(char* bytes,size_t a,size_t b,void* p){auto& self=*static_cast<NativeHlsInput*>(p);if(a && b>SIZE_MAX/a)return 0;size_t n=a*b,left=n;
        while(left){pthread_mutex_lock(&self.mutex);while(self.count==Capacity && !self.cancelled.load())pthread_cond_wait(&self.changed,&self.mutex);if(self.cancelled.load()){pthread_mutex_unlock(&self.mutex);return 0;}
            size_t at=(self.head+self.count)%Capacity,take=std::min(left,std::min(Capacity-self.count,Capacity-at));memcpy(static_cast<char*>(self.ring.memory.address)+at,bytes,take);self.count+=take;bytes+=take;left-=take;pthread_cond_broadcast(&self.changed);pthread_mutex_unlock(&self.mutex);}return n;}
    void work(){uint64_t next=0;bool initial=true,ok=true;unsigned segments=0,retries=0;std::string initialization;
        while(!cancelled.load()){
            smarttube::Request request;request.httpGet=true;request.url=url;request.userAgent=agent;std::string body,error;smarttube::LiveHlsMediaInfo media;
            NativeLivePlaylist playlist;bool fetched=ytFetch(request,body,log,&cancelled,smarttube::LiveHlsMediaLimit,NativeLivePlaylist::write,&playlist,10) && playlist.finish(body);log("native_live_playlist_compact ok=%d bytes=%zu",fetched,body.size());
            if(!fetched || !smarttube::validateLiveHlsMedia(body,url,error,&media) || media.byteRanges){if(cancelled.load())break;if(++retries<4){sceKernelUsleep(200000);continue;}ok=false;log("native_live_playlist_failed fetched=%d byteranges=%d",fetched,media.byteRanges);break;}retries=0;
            if(initial){next=media.sequence+(media.segmentUrls.size()>3?media.segmentUrls.size()-3:0);initial=false;log("native_live_window segments=%zu target_seconds=%u fragmented=%d",media.segmentUrls.size(),media.targetSeconds,media.fragmented);}
            if(next<media.sequence){ok=false;log("native_live_window_gap missed=%llu",(unsigned long long)(media.sequence-next));break;}
            if(!media.initialization.empty() && media.initialization!=initialization){request.url=media.initialization;std::string unused;if(!ytFetch(request,unused,log,&cancelled,4*1024*1024,write,this,60)){ok=false;break;}initialization=media.initialization;}
            for(size_t i=0;i<media.segmentUrls.size() && !cancelled.load();++i){uint64_t sequence=media.sequence+i;if(sequence<next)continue;request.url=media.segmentUrls[i];std::string unused;
                if(!ytFetch(request,unused,log,&cancelled,16*1024*1024,write,this,60)){ok=false;break;}next=sequence+1;++segments;if(segments%10==0)log("native_live_segments count=%u",segments);}
            if(!ok || media.ended)break;unsigned wait=std::clamp(media.targetSeconds*5,2u,20u);for(unsigned i=0;i<wait && !cancelled.load();++i)sceKernelUsleep(100000);
        }
        pthread_mutex_lock(&mutex);done=true;failed=!ok && !cancelled.load();pthread_cond_broadcast(&changed);pthread_mutex_unlock(&mutex);log("native_live_network_end segments=%u failed=%d cancelled=%d",segments,!ok,cancelled.load());
    }
public:
    std::atomic<bool> cancelled{false};
    NativeHlsInput(DecoderApi& decoder,Log trace):api(decoder),log(trace),ring(api,log){}
    bool start(const std::string& source,const std::string& userAgent){if(source.compare(0,8,"https://") || !ring.open(Capacity))return false;url=source;agent=userAgent;pthread_attr_t attr;int rc=pthread_attr_init(&attr);if(rc)return false;rc=pthread_attr_setstacksize(&attr,1024*1024);if(!rc)rc=pthread_create(&worker,&attr,entry,this);pthread_attr_destroy(&attr);started=rc==0;return started;}
    static int read(void* p,uint8_t* bytes,int size){if(size<=0)return AVERROR(EINVAL);auto& self=*static_cast<NativeHlsInput*>(p);pthread_mutex_lock(&self.mutex);while(!self.count && !self.done && !self.cancelled.load())pthread_cond_wait(&self.changed,&self.mutex);
        size_t n=std::min(size_t(size),std::min(self.count,Capacity-self.head));if(n){memcpy(bytes,static_cast<char*>(self.ring.memory.address)+self.head,n);self.head=(self.head+n)%Capacity;self.count-=n;}bool bad=self.failed;pthread_cond_broadcast(&self.changed);pthread_mutex_unlock(&self.mutex);return n?int(n):bad?AVERROR(EIO):AVERROR_EOF;}
    void cancel(){cancelled=true;pthread_mutex_lock(&mutex);pthread_cond_broadcast(&changed);pthread_mutex_unlock(&mutex);}
    void finish(){cancel();if(started){pthread_join(worker,nullptr);started=false;}}
    ~NativeHlsInput(){finish();pthread_cond_destroy(&changed);pthread_mutex_destroy(&mutex);}
};
class NativeLiveDecoder {
    DecoderApi& api;NativeHlsInput& input;MediaPcm& audio;Log log;DirectVideoRangeCache pictures;pthread_mutex_t mutex=PTHREAD_MUTEX_INITIALIZER;pthread_t worker{};bool started=false;
    static constexpr unsigned Slots=24,MaxWidth=1280,MaxHeight=720;static constexpr size_t SlotBytes=MaxWidth*MaxHeight*3/2;
    unsigned mode=0;unsigned head=0,count=0;int64_t pts[Slots]{};unsigned widths[Slots]{},heights[Slots]{};
    static void* entry(void* p){static_cast<NativeLiveDecoder*>(p)->work();return nullptr;}
    bool put(const AVFrame& f,int64_t stamp){if(f.width<2 || f.width>int(MaxWidth) || f.height<2 || f.height>int(MaxHeight) || (f.width&1) || (f.height&1) || f.format!=AV_PIX_FMT_YUV420P || !f.data[0] || !f.data[1] || !f.data[2] || f.linesize[0]<f.width || f.linesize[1]<f.width/2 || f.linesize[2]<f.width/2)return false;
        for(;;){if(cancelled.load())return false;pthread_mutex_lock(&mutex);if(count<Slots){unsigned at=(head+count)%Slots;auto* dest=static_cast<uint8_t*>(pictures.memory.address)+at*SlotBytes;pthread_mutex_unlock(&mutex);
                size_t ybytes=size_t(f.width)*f.height;for(int y=0;y<f.height;++y)memcpy(dest+size_t(y)*f.width,f.data[0]+size_t(y)*f.linesize[0],f.width);
                for(int y=0;y<f.height/2;++y)for(int x=0;x<f.width/2;++x){dest[ybytes+size_t(y)*f.width+x*2]=f.data[1][size_t(y)*f.linesize[1]+x];dest[ybytes+size_t(y)*f.width+x*2+1]=f.data[2][size_t(y)*f.linesize[2]+x];}
                pthread_mutex_lock(&mutex);pts[at]=stamp;widths[at]=f.width;heights[at]=f.height;++count;pthread_mutex_unlock(&mutex);return true;}pthread_mutex_unlock(&mutex);sceKernelUsleep(1000);}
    }
    void work(){AVFormatContext* format=avformat_alloc_context();auto* bytes=static_cast<uint8_t*>(av_malloc(65536));AVIOContext* io=bytes?avio_alloc_context(bytes,65536,0,&input,NativeHlsInput::read,nullptr,nullptr):nullptr;AVPacket* packet=av_packet_alloc();AVFrame* frame=av_frame_alloc();AVCodecContext* video=nullptr,*sound=nullptr;SwrContext* resampler=nullptr;bool ok=format && io && packet && frame;int vi=-1,ai=-1;
        if(ok){format->pb=io;format->flags|=AVFMT_FLAG_CUSTOM_IO;format->probesize=512*1024;format->max_analyze_duration=3000000;int rc=avformat_open_input(&format,nullptr,nullptr,nullptr);if(rc>=0)rc=avformat_find_stream_info(format,nullptr);log("native_live_demux rc=%d",rc);ok=rc>=0;}
        auto open=[&](int track,AVCodecID expected,int threads){if(track<0)return static_cast<AVCodecContext*>(nullptr);auto* params=format->streams[track]->codecpar;if(params->codec_id!=expected)return static_cast<AVCodecContext*>(nullptr);auto* codec=avcodec_find_decoder(expected);auto* ctx=codec?avcodec_alloc_context3(codec):nullptr;if(ctx){ctx->thread_count=threads;ctx->thread_type=FF_THREAD_FRAME|FF_THREAD_SLICE;ctx->max_pixels=MaxWidth*MaxHeight;int rc=avcodec_parameters_to_context(ctx,params);if(rc>=0)rc=avcodec_open2(ctx,codec,nullptr);if(rc<0)avcodec_free_context(&ctx);}return ctx;};
        if(ok){vi=av_find_best_stream(format,AVMEDIA_TYPE_VIDEO,-1,-1,nullptr,0);ai=av_find_best_stream(format,AVMEDIA_TYPE_AUDIO,-1,-1,nullptr,0);if(mode!=2)video=open(vi,AV_CODEC_ID_H264,6);if(mode!=1)sound=open(ai,AV_CODEC_ID_AAC,1);ok=(mode==2 || (video && video->width<=int(MaxWidth) && video->height<=int(MaxHeight))) && (mode==1 || sound);if(mode==2)vi=-1;if(mode==1)ai=-1;log("native_live_tracks mode=%u video=%d audio=%d",mode,video!=nullptr,sound!=nullptr);}
        if(ok && sound){AVChannelLayout stereo=AV_CHANNEL_LAYOUT_STEREO;ok=swr_alloc_set_opts2(&resampler,&stereo,AV_SAMPLE_FMT_S16,48000,&sound->ch_layout,sound->sample_fmt,sound->sample_rate,0,nullptr)>=0 && swr_init(resampler)>=0;}
        int64_t lastPts=-1,nextAudioPts=-1;auto drain=[&](AVCodecContext* codec,bool isAudio){for(;;){if(cancelled.load())return false;int rc=avcodec_receive_frame(codec,frame);if(rc==AVERROR(EAGAIN) || rc==AVERROR_EOF)return true;if(rc<0)return false;int64_t stamp=frame->best_effort_timestamp==AV_NOPTS_VALUE?-1:av_rescale_q(frame->best_effort_timestamp,format->streams[isAudio?ai:vi]->time_base,AVRational{1,1000000});bool valid=true;
                if(isAudio){if(stamp<0)stamp=nextAudioPts;if(stamp>=0 && sound->sample_rate>0)nextAudioPts=stamp+av_rescale_q(frame->nb_samples,AVRational{1,sound->sample_rate},AVRational{1,1000000});alignas(256) int16_t pcm[16384];uint8_t* out[]={reinterpret_cast<uint8_t*>(pcm)};int samples=swr_convert(resampler,out,8192,const_cast<const uint8_t**>(frame->extended_data),frame->nb_samples);if(samples<0 || samples>8192 || stamp<0)valid=false;else{if(audioOrigin.load()<0)audioOrigin=stamp;valid=audio.write(pcm,unsigned(samples));if(valid && !audioStarted.load() && samples>=1024){valid=audio.start();audioStarted=valid;}}}
                else{if(stamp<0)stamp=lastPts<0?0:lastPts+33367;lastPts=stamp;valid=put(*frame,stamp);}av_frame_unref(frame);if(!valid)return false;}};
        int rc=0;while(ok && !cancelled.load() && (rc=av_read_frame(format,packet))>=0){auto* ctx=packet->stream_index==vi?video:packet->stream_index==ai?sound:nullptr;if(ctx){int sent=avcodec_send_packet(ctx,packet);if(sent==AVERROR(EAGAIN)){ok=drain(ctx,ctx==sound);if(ok)sent=avcodec_send_packet(ctx,packet);}ok=ok && sent>=0 && drain(ctx,ctx==sound);}av_packet_unref(packet);}
        if(ok && !cancelled.load() && rc==AVERROR_EOF){if(sound)ok=avcodec_send_packet(sound,nullptr)>=0 && drain(sound,true);if(ok && video)ok=avcodec_send_packet(video,nullptr)>=0 && drain(video,false);}if(ok && !cancelled.load() && rc!=AVERROR_EOF)ok=false;failed=!ok && !cancelled.load();swr_free(&resampler);av_frame_free(&frame);av_packet_free(&packet);avcodec_free_context(&sound);avcodec_free_context(&video);avformat_close_input(&format);if(io){av_freep(&io->buffer);avio_context_free(&io);}else av_free(bytes);done=true;log("native_live_decoder_end failed=%d cancelled=%d",failed.load(),cancelled.load());
    }
public:
    std::atomic<bool> cancelled{false},done{false},failed{false},audioStarted{false};std::atomic<int64_t> audioOrigin{-1};
    NativeLiveDecoder(DecoderApi& decoder,NativeHlsInput& source,MediaPcm& sink,Log trace,unsigned tracks=0):api(decoder),input(source),audio(sink),log(trace),pictures(api,log),mode(tracks){}
    bool start(){if(mode>2 || (mode!=2 && !pictures.open((Slots*SlotBytes+0x3fff)&~size_t(0x3fff))))return false;pthread_attr_t attr;int rc=pthread_attr_init(&attr);if(rc)return false;rc=pthread_attr_setstacksize(&attr,2*1024*1024);if(!rc)rc=pthread_create(&worker,&attr,entry,this);pthread_attr_destroy(&attr);started=rc==0;return started;}
    bool front(SceVideodec2OutputInfo& out,int64_t& stamp){pthread_mutex_lock(&mutex);bool ready=count>0;if(ready){out={};out.size=sizeof(out);out.valid=1;out.width=widths[head];out.height=heights[head];out.pitch=out.pitch_bytes=out.width;out.buffer=static_cast<uint8_t*>(pictures.memory.address)+head*SlotBytes;out.buffer_size=size_t(out.width)*out.height*3/2;stamp=pts[head];}pthread_mutex_unlock(&mutex);return ready;}
    void pop(){pthread_mutex_lock(&mutex);if(count){head=(head+1)%Slots;--count;}pthread_mutex_unlock(&mutex);}
    void finish(){cancelled=true;audio.cancel();input.cancel();if(started){pthread_join(worker,nullptr);started=false;}}
    ~NativeLiveDecoder(){finish();pthread_mutex_destroy(&mutex);}
};
template<class Presenter,class Audio=MediaPcm> inline bool playNativeLive(DecoderApi& api,Presenter& presenter,const YouTubeSelection& source,Log log,uint64_t (*clockUs)(),int& action){
    action=0;smarttube::Request request;request.httpGet=true;request.url=source.liveUrl;request.userAgent=source.agent;std::string master,error;smarttube::LiveHlsVariant variant;smarttube::LiveHlsDiagnostics diagnostic;
    bool ok=ytFetch(request,master,log,nullptr,smarttube::LiveHlsMediaLimit,nullptr,nullptr,10) && smarttube::selectLiveHls(master,request.url,720,30,variant,error,&diagnostic);
    log("native_live_selection ok=%d variants=%u accepted=%u height=%u fps=%u external_audio=%d",ok,diagnostic.variants,diagnostic.accepted,variant.height,variant.fps,!variant.audioUrl.empty());
    if(!ok){NativePlaybackError=error.empty()?"Unable to load live broadcast manifest":error;return false;}
    bool separate=!variant.audioUrl.empty();NativeHlsInput input(api,log),audioInput(api,log);Audio audio(log,clockUs);audio.configureSampleClock(true);audio.configureCapacity(64);NativeLiveDecoder decoder(api,input,audio,log,separate?1:0),audioDecoder(api,audioInput,audio,log,2);auto& audioTrack=separate?audioDecoder:decoder;
    presenter.resetMetrics();presenter.configurePlayerUi(true,0,variant.height,variant.fps?variant.fps:30,0);presenter.setBetaDuration(0);presenter.updateBetaVideo(source.metadata);presenter.setLiveVideo(true);
    ok=audio.open() && input.start(variant.url,source.agent) && (!separate || audioInput.start(variant.audioUrl,source.agent)) && decoder.start() && (!separate || audioDecoder.start());uint64_t displayed=0,dropped=0,polls=0,deadline=clockUs()+20000000;bool stopped=false;
    while(ok){if(clockUs()>deadline){ok=false;break;}SceVideodec2OutputInfo picture{};int64_t stamp=0;bool ready=decoder.front(picture,stamp);
        if(MediaControlPoll && audioTrack.audioStarted.load()){uint64_t pollStart=clockUs();int result=MediaControlPoll(MediaControlContext,audio,log,polls++);deadline+=clockUs()-pollStart;if(result){action=result;stopped=result>0;ok=result>0;break;}}
        else if(NativeReadMenu){uint32_t keys=0;if(!NativeReadMenu(NativeReadMenuContext,keys)){ok=false;break;}if(keys&(PS5_PAD_BUTTON_CIRCLE|PS5_PAD_BUTTON_OPTIONS)){action=1;stopped=true;break;}}
        if(!ready || !audioTrack.audioStarted.load()){if(decoder.done.load()){ok=displayed>0 && !decoder.failed.load();break;}if(clockUs()>deadline){ok=false;break;}sceKernelUsleep(1000);continue;}
        int64_t origin=audioTrack.audioOrigin.load();if(origin<0 || stamp<origin){decoder.pop();continue;}uint64_t relative=uint64_t(stamp-origin),media=0;
        bool haveClock=audio.clockSnapshot(media);if(!haveClock){if(clockUs()>deadline || audio.unhealthy()){ok=false;break;}sceKernelUsleep(1000);continue;}
        if(relative+150000<media){decoder.pop();++dropped;continue;}
        if(media<relative){sceKernelUsleep(1000);continue;}
        presenter.setPlayerTime(int64_t(relative));presenter.setTarget(clockUs());ok=presenter.frame(picture);decoder.pop();if(ok){++displayed;deadline=clockUs()+20000000;}
    }
    decoder.finish();if(separate)audioDecoder.finish();input.finish();audioInput.finish();bool closed=audio.finish(false);presenter.setLiveVideo(false);log("native_live_playback_result ok=%d stopped=%d pictures=%llu dropped_late=%llu action=%d",ok,stopped,(unsigned long long)displayed,(unsigned long long)dropped,action);if(!ok)NativePlaybackError="Live playback interrupted. Select the broadcast again to reconnect.";return ok && closed && (displayed || stopped);
}
}
