#pragma once
#include "../../src/shared/live_hls.h"
#include "live_playlist_window.h"
#include "live_input_probe.h"
#include "live_timeline.h"
#include "live_chroma.h"
#include "live_hls_sample.h"
#include "live_recovery.h"
#include "live_adaptive.h"
#include "live_dash.h"
#include "live_master_refresh.h"
#include "live_track_recheck.h"
#include "native_buffer_policy.h"
namespace pstube_native {
inline unsigned NativeSelectedLiveHeight=0,NativeLiveVerificationStatus=0;
inline int64_t NativeLivePositionUs=0,NativeLiveWatchedUs=0;
inline void nativeLiveAllocationReport(Log log,const char* label){
#ifdef PSTUBE_NATIVE_ALLOC_AUDIT
reportAllocationAudit(log,label);
#else
(void)log;(void)label;
#endif
}


// Bounded, cancellable HLS transport. Playlists/segments are consumed incrementally;
// signed media URLs never receive the account Authorization header.
enum class LiveReaderRole { Video, SeparateAudio, MuxedAudio };
class NativeHlsInput {
    const LiveDecoderSample* sample=nullptr;
    DecoderApi& api;Log log;DirectVideoRangeCache ring,sabrResponse;pthread_mutex_t mutex=PTHREAD_MUTEX_INITIALIZER;pthread_cond_t changed=PTHREAD_COND_INITIALIZER;pthread_t worker{};
    size_t head=0,count=0;size_t capacity=size_t(nativeBufferProfile(NativeBufferLevel).liveMiB)*1024*1024;bool started=false,done=false,failed=false;std::string url,agent;LiveAdaptiveVideo adaptive;
    static void* entry(void* p){static_cast<NativeHlsInput*>(p)->work();return nullptr;}
    NativeHlsInput* audioReader=nullptr;
    LiveMasterRefresh* masterRefresh=nullptr;
    LiveReaderRole role=LiveReaderRole::Video;
    uint64_t writerWaitUs=0,readerWaitUs=0;
    static uint64_t monotonicUs(){
        timespec stamp{};clock_gettime(CLOCK_MONOTONIC,&stamp);
        return uint64_t(stamp.tv_sec)*1000000+uint64_t(stamp.tv_nsec)/1000;
    }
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
    bool enqueue(const char* bytes,size_t n){auto& self=*this;size_t left=n;
        while(left){pthread_mutex_lock(&self.mutex);if(self.count==self.capacity){
                uint64_t start=monotonicUs();
                while(self.count==self.capacity && !self.cancelled.load())pthread_cond_wait(&self.changed,&self.mutex);
                self.writerWaitUs+=monotonicUs()-start;
            }if(self.cancelled.load()){pthread_mutex_unlock(&self.mutex);return 0;}
            size_t at=(self.head+self.count)%self.capacity,take=std::min(left,std::min(self.capacity-self.count,self.capacity-at));memcpy(static_cast<char*>(self.ring.memory.address)+at,bytes,take);self.count+=take;bytes+=take;left-=take;pthread_cond_broadcast(&self.changed);pthread_mutex_unlock(&self.mutex);}return true;}
    static constexpr size_t SabrLimit=16u*1024*1024;
    struct ReplyBuffer {
        char* bytes;size_t length=0;
        static size_t append(char* data,size_t size,size_t count,void* context){
            auto& buffer=*static_cast<ReplyBuffer*>(context);
            if(size && count>(SabrLimit-buffer.length)/size)return 0;
            size_t n=size*count;memcpy(buffer.bytes+buffer.length,data,n);buffer.length+=n;return n;
        }
    };
    uint64_t audioStartMs=0;
    bool readSabr(CURL* connection){
        const bool audioOnly=role==LiveReaderRole::SeparateAudio;
        const auto& track=adaptive.sabr;
        std::string endpoint=adaptive.url,cookie;SabrPosition last;
        bool probe=!audioOnly,initialized=false;uint64_t time=audioStartMs;unsigned redirects=0,pendingRetries=0;
        SabrLiveWait liveWait;
        for(uint64_t rn=0;!cancelled.load();++rn){
            smarttube::Request req;
            req.url=sabrRequestUrl(endpoint,rn);if(req.url.empty())return false;
            req.userAgent=adaptive.agent;req.contentType="application/x-protobuf";req.accept="application/vnd.yt-ump";
            req.body=sabrRequest(track,probe,time,last,cookie,audioOnly);
            ReplyBuffer buffer{static_cast<char*>(sabrResponse.memory.address)};
            std::string unused;
            if(!ytFetch(req,unused,log,&cancelled,SabrLimit,ReplyBuffer::append,&buffer,probe?5:12,nullptr,connection))return false;
            SabrReply reply;
            if(!reply.parse({buffer.bytes,buffer.length},track,probe,audioOnly)){
                log("native_live_sabr_response_failed request=%llu part=%u protection=%u server_retries=%u bytes=%zu",(unsigned long long)rn,reply.failurePart,reply.protectionStatus,reply.serverRetries,buffer.length);
                if(reply.protectionStatus)
                    log("native_live_verification stage=%s metadata_head=%d media_headers=%u media_parts=%u retry_limit_present=%d first_itag=%u init=%d",
                        probe?"live_head":audioOnly?"audio":"video",reply.head!=0,reply.mediaHeaders,reply.mediaParts,reply.retryLimitPresent,reply.firstHeaderItag,reply.firstHeaderInit);
                if(reply.protectionStatus){
                    SabrMediaEvidence evidence;
                    bool complete=evidence.inspect({buffer.bytes,buffer.length},track);
                    log("native_live_verification_media request=%llu video_itag=%u status=%u complete_scan=%d audio_headers=%u video_init_headers=%u video_headers=%u video_bytes=%llu complete_video_segments=%u request_kind=%s",
                        (unsigned long long)rn,track.itag,reply.protectionStatus,complete,evidence.audioHeaders,
                        evidence.videoInitHeaders,evidence.videoHeaders,(unsigned long long)evidence.videoBytes,evidence.completeVideoSegments,probe?"audio_timing":audioOnly?"audio_media":"video_media");
                }
                verificationStatus=reply.protectionStatus;
                if(reply.mayRetryProtection(pendingRetries)){
                    ++pendingRetries;
                    uint64_t wait=std::max<uint64_t>(500u*pendingRetries,reply.backoff);
                    while(wait && !cancelled.load()){
                        unsigned slice=unsigned(std::min<uint64_t>(wait,100));
                        sceKernelUsleep(slice*1000);wait-=slice;
                    }
                    continue;
                }
                return false;
            }
            verificationStatus=0;pendingRetries=0;
            if(!reply.redirect.empty()){
                if(++redirects>2 || !nativeGoogleMediaOrigin(reply.redirect))return false;
                endpoint=std::move(reply.redirect);continue;
            }
            if(!reply.cookie.empty())cookie=std::move(reply.cookie);
            if(probe){
                if(!reply.head){log("native_live_sabr_head_missing=1");return false;}
                uint64_t lead=3000ULL*(adaptive.seconds?adaptive.seconds:5);
                time=reply.head>lead?reply.head-lead:0;probe=false;
                log("native_live_sabr_head itag=%u time_ms=%llu start_ms=%llu",track.itag,(unsigned long long)reply.head,(unsigned long long)time);
                continue;
            }
            bool advanced=false;
            for(const auto& segment:reply.segments){
                if(!segment.wanted || (segment.init && initialized))continue;
                if(!segment.init && last.valid){
                    if(segment.pos.sequence<=last.sequence)continue;
                    if(segment.pos.sequence!=last.sequence+1){log("native_live_sabr_gap=1");return false;}
                }
                // The full response passed UMP validation. Release the decoder before
                // enqueueing a segment which may be larger than the ring itself.
                if(segment.init && segment.size>=capacity)return false;
                if(!ring.memory.address){
                    if(!ring.open(capacity))return false;
                    log("native_live_delivery_buffer ring_bytes=%zu",capacity);
                }
                if(!segment.init && !sabrMediaReady.load()){
                    firstMediaMs=segment.pos.start;
                    sabrMediaReady=true;
                }
                for(auto bytes:segment.chunks)if(!enqueue(bytes.data(),bytes.size()))return false;
                if(segment.init){initialized=true;continue;}
                if(!last.valid)log("native_live_sabr_first_segment itag=%u seq=%llu bytes=%llu",track.itag,(unsigned long long)segment.pos.sequence,(unsigned long long)segment.size);
                advanced=true;last=segment.pos;time=last.start+last.duration;
            }
            if(reply.endOfTrack && last.valid){sabrEnded=true;return true;}
            uint64_t wait=0;
            const uint64_t targetMs=last.valid?last.duration:uint64_t(adaptive.seconds)*1000;
            if(!liveWait.next(advanced,monotonicUs()/1000,targetMs,reply.backoff,wait)){
                log("native_live_sabr_wait_expired itag=%u",audioOnly?track.audioItag:track.itag);
                return false;
            }
            if(!advanced)log("native_live_sabr_wait itag=%u delay_ms=%llu",audioOnly?track.audioItag:track.itag,(unsigned long long)wait);
            while(wait && !cancelled.load()){unsigned slice=unsigned(std::min<uint64_t>(wait,100));sceKernelUsleep(slice*1000);wait-=slice;}
        }
        return true;
    }
    void work(){
        LiveSamplePlaylist fixture;
        if(sample && !fixture.open(*sample)){endStream(true);if(audioReader)audioReader->endStream(true);return;}
        struct Connection {CURL* handle;~Connection(){if(handle)curl_easy_cleanup(handle);}} connection{sample?nullptr:curl_easy_init()};
        if(adaptive.sabr.itag){
            bool ok=connection.handle && readSabr(connection.handle);
            interrupted=!ok && !cancelled.load();endStream(interrupted.load());return;
        }
        auto monotonicMs=[](){
            timespec now{};clock_gettime(CLOCK_MONOTONIC,&now);
            return uint64_t(now.tv_sec)*1000+uint64_t(now.tv_nsec)/1000000;
        };
        uint64_t next=0;bool initial=true,ok=true;unsigned segments=0,retries=0,segmentRefreshes=0;std::string initialization;
        while(!cancelled.load()){
            const auto playlistStart=monotonicMs();
            const auto priorNext=next;
            smarttube::Request request;request.httpGet=true;request.url=url;request.userAgent=agent;std::string body,error;smarttube::LiveHlsMediaInfo media;
            NativeLivePlaylist playlist;bool fetched=(sample?fixture.playlist(request.url,playlist):ytFetch(request,body,log,&cancelled,NativeLivePlaylist::WireLimit,NativeLivePlaylist::write,&playlist,25,nullptr,connection.handle,true)) && playlist.finish(body);log("native_live_playlist_compact ok=%d bytes=%zu wire_bytes=%zu rejected=%u",fetched,body.size(),playlist.wireBytes(),playlist.rejectionCode());
            if(!fetched || !smarttube::validateLiveHlsMedia(body,url,error,&media) || media.byteRanges){if(cancelled.load())break;if(++retries<4){sceKernelUsleep(200000);continue;}ok=false;log("native_live_playlist_failed fetched=%d byteranges=%d",fetched,media.byteRanges);break;}retries=0;
            if(!initial && playlist.missedBoundary(next,media.sequence)){
                log("native_live_resync expected=%llu first=%llu cause=playlist_timeline",(unsigned long long)next,(unsigned long long)media.sequence);
                ok=false;break;
            }
            if(initial){next=media.sequence+(media.segmentUrls.size()>3?media.segmentUrls.size()-3:0);initial=false;log("native_live_window segments=%zu target_seconds=%u fragmented=%d",media.segmentUrls.size(),media.targetSeconds,media.fragmented);}
            if(!adaptive.dashInit.empty() && initialization.empty()){
                request.url=adaptive.dashInit;request.userAgent=adaptive.agent;std::string unused;
                if(!ytFetch(request,unused,log,&cancelled,4*1024*1024,write,this,12,nullptr,connection.handle)){ok=false;break;}
                initialization=adaptive.dashInit;
            }
            if(adaptive.url.empty() && !media.initialization.empty() && media.initialization!=initialization){request.url=media.initialization;std::string unused;if(!(sample?fixture.transfer(request.url,write,this):ytFetch(request,unused,log,&cancelled,4*1024*1024,write,this,60,nullptr,connection.handle))){ok=false;break;}initialization=media.initialization;}
            bool refreshFailedSegment=false;
            for(size_t i=0;i<media.segmentUrls.size() && !cancelled.load();++i){uint64_t sequence=media.sequence+i;if(sequence<next)continue;request.url=media.segmentUrls[i];std::string unused;
                if(!adaptive.url.empty()){
                    std::string number;
                    if(!liveSegmentNumber(request.url,number) && nativeGoogleMediaOrigin(request.url)){
                        LiveSegmentHeader sequence;
                        request.userAgent=agent;
                        if(ytFetch(request,unused,log,&cancelled,1024,nullptr,nullptr,3,nullptr,connection.handle,false,&sequence) && !sequence.invalid)
                            number=sequence.number;
                        log("native_live_segment_header usable=%d",!number.empty());
                    }
                    if(number.empty() || (adaptive.seconds && (media.targetSeconds+1<adaptive.seconds || adaptive.seconds+1<media.targetSeconds))){
                        log("native_live_adaptive_mismatch segment_seconds=%u playlist_target=%u",adaptive.seconds,media.targetSeconds);ok=false;break;
                    }
                    request.url=adaptive.dashMedia.empty()?liveSequenceUrl(adaptive.url,number):dashNumberedUrl(adaptive.dashMedia,number);if(request.url.empty()){ok=false;break;}request.userAgent=adaptive.agent;
                }
                bool refreshable=false;
                long status=0;
                bool delivered=sample?fixture.transfer(request.url,write,this):
                    ytFetch(request,unused,log,&cancelled,16*1024*1024,write,this,adaptive.url.empty()?60:12,nullptr,connection.handle,false,nullptr,&refreshable,&status);
                if(!delivered){
                    if(!segments && status==403 && !adaptive.url.empty() && !cancelled.load())firstSegmentRefused=true;
                    if(refreshable && segmentRefreshes<2 && !cancelled.load()){
                        ++segmentRefreshes;
                        log("native_live_segment_refresh sequence=%llu attempt=%u track=%s",(unsigned long long)sequence,
                            segmentRefreshes,role==LiveReaderRole::Video?"video":"audio");
                        refreshFailedSegment=true;
                    }else ok=false;
                    break;
                }
                if(segmentRefreshes)log("native_live_segment_recovered sequence=%llu attempts=%u",(unsigned long long)sequence,segmentRefreshes);
                segmentRefreshes=0;
                next=sequence+1;
                completedSegments=++segments;
                if(segments%10==0)log("native_live_segments count=%u",segments);
            }
            if(refreshFailedSegment){
                // Release idle TLS connections before obtaining the updated segment list.
                curl_easy_cleanup(connection.handle);
                connection.handle=nullptr;
                for(unsigned n=0;n<segmentRefreshes*5 && !cancelled.load();++n)sceKernelUsleep(50000);
                if(cancelled.load())break;
                connection.handle=curl_easy_init();
                if(!connection.handle){ok=false;break;}
                continue;
            }
            if(!ok || media.ended)break;
            // Slow segment delivery already consumed part (or all) of the poll interval.
            uint64_t interval=liveReloadIntervalMs(media.targetSeconds,next!=priorNext);
            const uint64_t pollAt=playlistStart+interval;
            while(!cancelled.load()){
                uint64_t now=monotonicMs();
                if(now>=pollAt)break;
                if(masterRefresh && masterRefresh->pending.load()){
                    masterRefresh->fetchWhileIdle(connection.handle,cancelled,pollAt-now,role==LiveReaderRole::Video?"video":"audio");
                    now=monotonicMs();
                    if(now>=pollAt)break;
                }
                sceKernelUsleep(unsigned(std::min<uint64_t>(pollAt-now,100))*1000);
            }
        }
        interrupted=!ok && !cancelled.load();endStream(interrupted.load());if(audioReader)audioReader->endStream(!ok && !cancelled.load());log("native_live_network_end segments=%u failed=%d cancelled=%d",segments,!ok,cancelled.load());
    }
public:
    std::atomic<uint64_t> firstMediaMs{0};
    std::atomic<unsigned> completedSegments{0};
    bool firstSegmentRefused=false; // Read after the worker joins.
    unsigned verificationStatus=0; // Read by the playback thread after joining the reader.
    std::atomic<bool> cancelled{false},interrupted{false},sabrEnded{false},sabrMediaReady{false};
    NativeHlsInput(DecoderApi& decoder,Log trace):api(decoder),log(trace),ring(api,log),sabrResponse(api,log){}
    bool shareWith(NativeHlsInput& reader){
        if(started || !reader.ring.open(reader.capacity))return false;
        audioReader=&reader;
        return true;
    }
    bool start(const std::string& source,const std::string& userAgent,const LiveAdaptiveVideo& video={},const LiveDecoderSample* control=nullptr,LiveMasterRefresh* refresh=nullptr,LiveReaderRole readerRole=LiveReaderRole::Video,uint64_t startMs=0){audioStartMs=startMs;role=readerRole;masterRefresh=refresh;adaptive=video;sample=control;
        const size_t preset=size_t(nativeBufferProfile(NativeBufferLevel).liveMiB)*1024*1024;
        capacity=role==LiveReaderRole::SeparateAudio?preset/4:preset;
        if(adaptive.highRateNumberedVp9())capacity=preset*2;
        if((sample ? source!=sample->playlistUrl() || !sample->data || !sample->bytes : source.compare(0,8,"https://")!=0))return false;
        if(!adaptive.sabr.itag && !ring.open(capacity)){
            if(capacity<=preset || !ring.close())return false;
            capacity=preset;
            if(!ring.open(capacity))return false;
        }
        if(adaptive.sabr.itag && !sabrResponse.open(SabrLimit))return false;log("live_buffer_profile level=%s ring_bytes=%zu deferred=%d",nativeBufferProfile(NativeBufferLevel).name,capacity,adaptive.sabr.itag!=0);url=source;agent=userAgent;pthread_attr_t attr;int rc=pthread_attr_init(&attr);if(rc)return false;rc=pthread_attr_setstacksize(&attr,1024*1024);if(!rc)rc=pthread_create(&worker,&attr,entry,this);pthread_attr_destroy(&attr);started=rc==0;return started;}
    // The decoder is the only consumer. Leave the prefix in the ring so the
    // selected demuxer receives the original segment from byte zero.
    size_t peekPrefix(uint8_t* bytes,size_t wanted){
        pthread_mutex_lock(&mutex);
        while(count<wanted && !done && !cancelled.load())
            pthread_cond_wait(&changed,&mutex);
        size_t available=cancelled.load()?0:std::min(count,wanted);
        if(available){
            const size_t first=std::min(available,capacity-head);
            const auto* data=static_cast<const uint8_t*>(ring.memory.address);
            memcpy(bytes,data+head,first);
            memcpy(bytes+first,data,available-first);
        }
        pthread_mutex_unlock(&mutex);
        return available;
    }
    static int read(void* p,uint8_t* bytes,int size){if(size<=0)return AVERROR(EINVAL);auto& self=*static_cast<NativeHlsInput*>(p);pthread_mutex_lock(&self.mutex);if(!self.count && !self.done){
            uint64_t start=monotonicUs();
            while(!self.count && !self.done && !self.cancelled.load())pthread_cond_wait(&self.changed,&self.mutex);
            self.readerWaitUs+=monotonicUs()-start;
        }
        size_t n=std::min(size_t(size),std::min(self.count,self.capacity-self.head));if(n){memcpy(bytes,static_cast<char*>(self.ring.memory.address)+self.head,n);self.head=(self.head+n)%self.capacity;self.count-=n;}bool bad=self.failed;pthread_cond_broadcast(&self.changed);pthread_mutex_unlock(&self.mutex);return n?int(n):bad?AVERROR(EIO):AVERROR_EOF;}
    bool hasReserve(size_t target){
        pthread_mutex_lock(&mutex);
        bool enough=count>=target || done;
        pthread_mutex_unlock(&mutex);
        return enough;
    }
    void reportWaits(){
        log("native_live_video_io reader_empty_ms=%llu writer_full_ms=%llu ring_bytes=%zu",
            (unsigned long long)(readerWaitUs/1000),(unsigned long long)(writerWaitUs/1000),capacity);
    }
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
                for(int y=0;y<f.height/2;++y)
                    interleaveLiveChroma(dest+ybytes+size_t(y)*f.width,f.data[1]+size_t(y)*f.linesize[1],
                                         f.data[2]+size_t(y)*f.linesize[2],unsigned(f.width/2));
                }
                pthread_mutex_lock(&mutex);pts[at]=stamp;widths[at]=f.width;heights[at]=f.height;++count;pthread_mutex_unlock(&mutex);return true;}pthread_mutex_unlock(&mutex);sceKernelUsleep(1000);}
    }
    // A single-track MP4 initialization box already describes these codecs.
    // Scanning packets here can create a second decoder during cold startup.
    bool hasTrackHeader(const AVFormatContext& format)const{
        if(format.nb_streams!=1 || !format.iformat || !format.iformat->name ||
           strncmp(format.iformat->name,"mov,",4)!=0)return false;
        const AVStream& stream=*format.streams[0];
        if(stream.time_base.num<=0 || stream.time_base.den<=0)return false;
        const auto& p=*stream.codecpar;
        if(mode==1)return videoCodec==AV_CODEC_ID_VP9 && p.codec_id==videoCodec &&
            p.codec_type==AVMEDIA_TYPE_VIDEO && p.width>0 && p.height>0;
        return mode==2 && p.codec_type==AVMEDIA_TYPE_AUDIO &&
            (p.codec_id==AV_CODEC_ID_AAC || p.codec_id==AV_CODEC_ID_OPUS) &&
            p.sample_rate>0 && p.ch_layout.nb_channels>0 && p.extradata && p.extradata_size>0;
    }
    void work(){AVFormatContext* format=avformat_alloc_context();auto* bytes=static_cast<uint8_t*>(av_malloc(65536));AVIOContext* io=bytes?avio_alloc_context(bytes,65536,0,&input,NativeHlsInput::read,nullptr,nullptr):nullptr;AVPacket* packet=av_packet_alloc();AVFrame* frame=av_frame_alloc();AVCodecContext* video=nullptr,*sound=nullptr;SwrContext* resampler=nullptr;bool ok=format && io && packet && frame;int vi=-1,ai=-1;
        if(ok){format->pb=io;format->flags|=AVFMT_FLAG_CUSTOM_IO;format->probesize=512*1024;format->max_analyze_duration=3000000;int score=0;
            const AVInputFormat* container=probeLiveInput(input,score);
            int rc=avformat_open_input(&format,nullptr,container,nullptr);
            log("native_live_demux_open mode=%u rc=%d probe=%s score=%d",mode,rc,container?container->name:"automatic",score);if(rc>=0){
                bool headerReady=hasTrackHeader(*format);
                if(!headerReady)rc=avformat_find_stream_info(format,nullptr);
                log("native_live_demux mode=%u header_ready=%d rc=%d",mode,headerReady,rc);
            }ok=rc>=0;}
        auto open=[&](int track,AVCodecID expected,int threads){
            if(track<0){log("native_live_codec_missing expected=%d track=%d",int(expected),track);return static_cast<AVCodecContext*>(nullptr);}
            auto* params=format->streams[track]->codecpar;auto* codec=avcodec_find_decoder(expected);
            log("native_live_codec_parameters track=%d actual=%d expected=%d decoder_found=%d width=%d height=%d format=%d",track,int(params->codec_id),int(expected),codec!=nullptr,params->width,params->height,params->format);
            if(params->codec_id!=expected || !codec)return static_cast<AVCodecContext*>(nullptr);
            const bool isVideo=params->codec_type==AVMEDIA_TYPE_VIDEO;
            static pthread_mutex_t openMutex=PTHREAD_MUTEX_INITIALIZER;
            for(unsigned attempt=1;attempt<=3 && !cancelled.load();++attempt){
                // Audio and video have independent demuxers. Limit peak allocation
                // during codec setup without serializing packet reads or decoding.
                pthread_mutex_lock(&openMutex);
                AVCodecContext* ctx=nullptr;
                if(isVideo && preparedVideo){ctx=preparedVideo;preparedVideo=nullptr;}
                else ctx=avcodec_alloc_context3(codec);
                const char* stage="context";
                int rc=AVERROR(ENOMEM);
                if(ctx){
                    stage="parameters";
                    rc=avcodec_parameters_to_context(ctx,params);
                    if(rc>=0){
                        stage="open";
                        ctx->thread_count=threads;
                        ctx->thread_type=isVideo?FF_THREAD_FRAME|FF_THREAD_SLICE:0;
                        if(isVideo){
                            ctx->max_pixels=smarttube::liveDecoderPixelLimit(MaxWidth,MaxHeight);
                            log("native_live_decoder_limit width=%u height=%u pixels=%lld",MaxWidth,MaxHeight,(long long)ctx->max_pixels);
                        }
                        rc=avcodec_open2(ctx,codec,nullptr);
                    }
                }
                if(rc<0)avcodec_free_context(&ctx);
                pthread_mutex_unlock(&openMutex);
                log("native_live_codec_open codec=%d rc=%d threads=%d width=%d height=%d attempt=%u stage=%s",
                    int(expected),rc,threads,params->width,params->height,attempt,stage);
                if(rc>=0)return ctx;
                if(rc!=AVERROR(ENOMEM) || attempt==3)break;
                threads=std::max(1,threads/2);
                sceKernelUsleep(25000*attempt);
            }
            return static_cast<AVCodecContext*>(nullptr);
        };
        if(ok){for(unsigned i=0;i<format->nb_streams;++i){auto* params=format->streams[i]->codecpar;log("native_live_stream index=%u type=%d codec=%d width=%d height=%d",i,int(params->codec_type),int(params->codec_id),params->width,params->height);if(params->codec_type==AVMEDIA_TYPE_VIDEO && params->codec_id==videoCodec && vi<0)vi=int(i);if(params->codec_type==AVMEDIA_TYPE_AUDIO && (params->codec_id==AV_CODEC_ID_AAC || params->codec_id==AV_CODEC_ID_OPUS) && ai<0)ai=int(i);}
            unsigned videoThreads=std::min(MaxWidth,MaxHeight)>720?6:2;
#ifdef PSTUBE_NATIVE_ALLOC_AUDIT
            if(std::min(MaxWidth,MaxHeight)>1080 && liveAllocationPool.capacity()<=LiveAllocationPool::Bytes)videoThreads=2;
#endif
            if(startupAudio){
                // AAC/Opus may allocate its working buffers on its first packet.
                // Let that happen before VP9 allocates large reference pictures.
                unsigned waited=0;
                while(waited<1500 && !startupAudio->firstAudioDecoded.load() &&
                      !startupAudio->done.load() && !cancelled.load()){
                    sceKernelUsleep(5000);
                    waited+=5;
                }
                log("native_live_audio_prime decoded=%d waited_ms=%u",startupAudio->firstAudioDecoded.load(),waited);
            }
            if(mode!=2)video=open(vi,videoCodec,std::min(videoThreads,videoThreadLimit));if(mode!=1)sound=open(ai,ai<0?AV_CODEC_ID_NONE:format->streams[ai]->codecpar->codec_id,1);
            ok=(mode==2 || (video && video->width<=int(MaxWidth) && video->height<=int(MaxHeight))) && (mode==1 || sound);if(mode==2)vi=-1;if(mode==1)ai=-1;log("native_live_tracks mode=%u video=%d audio=%d",mode,video!=nullptr,sound!=nullptr);}
        if(ok && sound){AVChannelLayout stereo=AV_CHANNEL_LAYOUT_STEREO;ok=swr_alloc_set_opts2(&resampler,&stereo,AV_SAMPLE_FMT_S16,48000,&sound->ch_layout,sound->sample_fmt,sound->sample_rate,0,nullptr)>=0 && swr_init(resampler)>=0;}
        AVRational rate=vi>=0?av_guess_frame_rate(format,format->streams[vi],nullptr):AVRational{};
        unsigned inferredVideoPts=0;
        int64_t stepUs=liveFrameStepUs(rate.num,rate.den,advertisedFps);
        unsigned packetErrors=0;uint64_t preparedSamples=0;int64_t lastPts=-1,nextAudioPts=LivePtsUnset,audioPtsBias=LivePtsUnset;auto drain=[&](AVCodecContext* codec,bool isAudio){for(;;){if(cancelled.load())return false;int rc=avcodec_receive_frame(codec,frame);if(rc==AVERROR(EAGAIN) || rc==AVERROR_EOF)return true;if(rc<0){if(rc==AVERROR(ENOMEM))packetOutOfMemory=true;log("native_live_receive_failed audio=%d rc=%d",isAudio,rc);if(rc==AVERROR_INVALIDDATA && ++packetErrors<=120)return true;return false;}int64_t stamp=frame->best_effort_timestamp==AV_NOPTS_VALUE?LivePtsUnset:av_rescale_q(frame->best_effort_timestamp,format->streams[isAudio?ai:vi]->time_base,AVRational{1,1000000});bool valid=true;
                if(isAudio){if(stamp==LivePtsUnset)stamp=nextAudioPts;if(stamp!=LivePtsUnset && sound->sample_rate>0)nextAudioPts=stamp+av_rescale_q(frame->nb_samples,AVRational{1,sound->sample_rate},AVRational{1,1000000});alignas(256) int16_t pcm[16384];uint8_t* out[]={reinterpret_cast<uint8_t*>(pcm)};int samples=swr_convert(resampler,out,8192,const_cast<const uint8_t**>(frame->extended_data),frame->nb_samples);if(samples>0)firstAudioDecoded=true;if(stamp==LivePtsUnset){av_frame_unref(frame);continue;}if(samples<0 || samples>8192 || stamp==LivePtsUnset)valid=false;else{unsigned trim=0;if(audioAnchor){while(audioAnchor->load()==LivePtsUnset && mode==2 && !cancelled.load())sceKernelUsleep(1000);auto anchor=audioAnchor->load();if(anchor==LivePtsUnset){av_frame_unref(frame);continue;}stamp=liveUnwrapPts(stamp,anchor);if(audioPtsBias==LivePtsUnset){audioPtsBias=(stamp-anchor>30000000 || anchor-stamp>30000000)?anchor-stamp:0;log("native_live_audio_timeline bias_us=%lld packed_audio_rebased=%d",(long long)audioPtsBias,audioPtsBias!=0);}stamp+=audioPtsBias;trim=liveAudioTrim(stamp,anchor,unsigned(samples));}if(valid && trim<unsigned(samples)){stamp+=int64_t(trim)*1000000/48000;if(audioOrigin.load()<0){audioOrigin=stamp;log("native_live_first_audio pts_us=%lld trimmed_samples=%u",(long long)stamp,trim);}valid=audio.write(pcm+trim*2,unsigned(samples)-trim);preparedSamples+=unsigned(samples)-trim;if(valid && preparedSamples>=1024)audioPrepared=true;if(valid && !deferAudioStart && !audioStarted.load() && audioPrepared.load()){valid=audio.start();audioStarted=valid;}}}}
                else{if(stamp==LivePtsUnset){if(lastPts<0){av_frame_unref(frame);continue;}++inferredVideoPts;stamp=lastPts+stepUs;}auto anchor=firstVideoStamp.load();if(anchor==LivePtsUnset){stamp=liveWrappedPts(stamp);firstVideoStamp=stamp;log("native_live_first_video pts_us=%lld format=%d width=%d height=%d",(long long)stamp,frame->format,frame->width,frame->height);}else stamp=liveUnwrapPts(stamp,anchor);lastPts=stamp;valid=put(*frame,stamp);if(!valid && !cancelled.load())log("native_live_frame_rejected format=%d width=%d height=%d",frame->format,frame->width,frame->height);}av_frame_unref(frame);if(!valid)return false;packetErrors=0;}};
        int rc=0;while(ok && !cancelled.load() && (rc=av_read_frame(format,packet))>=0){auto* ctx=packet->stream_index==vi?video:packet->stream_index==ai?sound:nullptr;if(ctx){int sent=avcodec_send_packet(ctx,packet);if(sent==AVERROR(EAGAIN)){ok=drain(ctx,ctx==sound);if(ok)sent=avcodec_send_packet(ctx,packet);}if(sent<0){if(sent==AVERROR(ENOMEM))packetOutOfMemory=true;log("native_live_send_failed audio=%d rc=%d packet_bytes=%d",ctx==sound,sent,packet->size);if(sent==AVERROR_INVALIDDATA && ++packetErrors<=120){av_packet_unref(packet);continue;}}ok=ok && sent>=0 && drain(ctx,ctx==sound);}av_packet_unref(packet);}
        if(ok && !cancelled.load() && rc==AVERROR_EOF){if(sound){
                ok=avcodec_send_packet(sound,nullptr)>=0 && drain(sound,true);
                if(ok && !cancelled.load()){
                    ok=audio.endInput();
                    log("native_live_audio_eof sealed=%d samples=%llu",ok,(unsigned long long)preparedSamples);
                }
            }if(ok && video)ok=avcodec_send_packet(video,nullptr)>=0 && drain(video,false);}if(ok && !cancelled.load() && rc!=AVERROR_EOF){log("native_live_read_failed mode=%u rc=%d",mode,rc);ok=false;}failed=!ok && !cancelled.load();swr_free(&resampler);av_frame_free(&frame);av_packet_free(&packet);avcodec_free_context(&sound);avcodec_free_context(&video);avformat_close_input(&format);if(io){av_freep(&io->buffer);avio_context_free(&io);}else av_free(bytes);if(vi>=0)log("native_live_cadence advertised_fps=%u inferred_pts=%u fallback_step_us=%lld",advertisedFps,inferredVideoPts,(long long)stepUs);done=true;log("native_live_decoder_end failed=%d cancelled=%d",failed.load(),cancelled.load());
    }
public:
    bool deferAudioStart=false;std::atomic<bool> cancelled{false},done{false},failed{false},audioStarted{false},audioPrepared{false};std::atomic<int64_t> audioOrigin{-1},firstVideoStamp{LivePtsUnset};
    void setAudioAnchor(std::atomic<int64_t>* anchor){audioAnchor=anchor;}
    NativeLiveDecoder(DecoderApi& decoder,NativeHlsInput& source,MediaPcm& sink,Log trace,unsigned tracks=0):api(decoder),input(source),audio(sink),log(trace),pictures(api,log),mode(tracks){}
    AVCodecID videoCodec=AV_CODEC_ID_H264;
    unsigned advertisedFps=0, videoThreadLimit=6;
    std::atomic<bool> packetOutOfMemory{false},firstAudioDecoded{false};
    const NativeLiveDecoder* startupAudio=nullptr;
    bool configureResolution(unsigned width,unsigned height,bool compactQueue=false){
        if(started || !smarttube::fitsUhd420(width,height))return false;
        MaxWidth=width;MaxHeight=height;
        unsigned quality=std::min(width,height);
        capacity=compactQueue?6:quality>1080?8:quality>720?12:24;
        SlotBytes=(size_t(width)*height*3/2+0x3fff)&~size_t(0x3fff);
        return true;
    }
    bool start(){if(mode>2 || (mode!=2 && !pictures.open((capacity*SlotBytes+0x3fff)&~size_t(0x3fff))))return false;if(mode!=2){auto* codec=avcodec_find_decoder(videoCodec);preparedVideo=codec?avcodec_alloc_context3(codec):nullptr;log("native_live_codec_prepare owner=ui decoder_found=%d allocated=%d errno=%d",codec!=nullptr,preparedVideo!=nullptr,errno);if(!preparedVideo){nativeLiveAllocationReport(log,"live_codec_prepare_failed");return false;}}pthread_attr_t attr;int rc=pthread_attr_init(&attr);if(rc)return false;rc=pthread_attr_setstacksize(&attr,2*1024*1024);if(!rc)rc=pthread_create(&worker,&attr,entry,this);pthread_attr_destroy(&attr);started=rc==0;return started;}
    bool front(SceVideodec2OutputInfo& out,int64_t& stamp){pthread_mutex_lock(&mutex);bool ready=count>0;if(ready){out={};out.size=sizeof(out);out.valid=1;out.width=widths[head];out.height=heights[head];out.pitch=out.pitch_bytes=out.width;out.buffer=static_cast<uint8_t*>(pictures.memory.address)+head*SlotBytes;out.buffer_size=size_t(out.width)*out.height*3/2;stamp=pts[head];}pthread_mutex_unlock(&mutex);return ready;}
    unsigned bufferedPictures(){
        pthread_mutex_lock(&mutex);unsigned n=count;pthread_mutex_unlock(&mutex);return n;
    }
    void pop(){pthread_mutex_lock(&mutex);if(count){head=(head+1)%capacity;--count;}pthread_mutex_unlock(&mutex);}
    void finish(){cancelled=true;audio.cancel();input.cancel();if(started){pthread_join(worker,nullptr);started=false;}}
    ~NativeLiveDecoder(){finish();avcodec_free_context(&preparedVideo);pthread_mutex_destroy(&mutex);}
};
inline VideoFormat playlistFormat(const smarttube::LiveHlsVariant& v){
    return {VideoDelivery::Playlist,v.width,v.height,unsigned(v.frameRate*1000+0.5),v.bandwidth,0,
        v.vp9?"VP9":v.hevc?"HEVC":"AVC"};
}
template<class Presenter,class Audio>
inline bool playNativeLiveOnce(DecoderApi& api,Presenter& presenter,const YouTubeSelection& source,Log log,
        uint64_t (*clockUs)(),int& action,const std::string* preparedMaster,bool* adaptiveAttempted,
        bool* interrupted,const LiveDecoderSample* sample,std::string* upgradeMaster,const unsigned* currentLimit,
        bool networkTest,bool recovering,std::string& retryMaster,LiveTrackRecheck* trackRecheck){
    if(upgradeMaster)upgradeMaster->clear();
    LiveMasterRefresh refresh;
    if(interrupted)*interrupted=false;
    if(adaptiveAttempted)*adaptiveAttempted=false;
    action=0;NativeLiveVerificationStatus=0;NativeSelectedLiveHeight=0;NativeLivePositionUs=NativeLiveWatchedUs=0;
#ifdef PSTUBE_NATIVE_ALLOC_AUDIT
    // Declare before decoder objects: all FFmpeg workers must join/free before unmap.
    struct LivePoolScope{DecoderApi& api;Log log;DirectVideoRangeCache memory;bool bound=false;LivePoolScope(DecoderApi& a,Log l):api(a),log(l),memory(a,l){}bool open(){if(liveAllocationPool.isActive()){log("native_live_allocator reused_process_pool=1 bytes=%zu",liveAllocationPool.capacity());return true;}bound=memory.open(LiveAllocationPool::Bytes) && liveAllocationPool.bind(memory.memory.address);log("native_live_allocator bound=%d bytes=%zu",bound,LiveAllocationPool::Bytes);return bound;}~LivePoolScope(){reportAllocationAudit(log,"live_decoder");log("native_live_allocator_end live=%u peak=%u recovered=%u invalid=%u",liveAllocationPool.live,liveAllocationPool.peak,liveAllocationPool.recoveries,liveAllocationPool.invalid);if(bound && !liveAllocationPool.unbind()){log("native_live_allocator_retained live_ownership=1");memory.memory.address=nullptr;memory.memory.offset=-1;}}} pool(api,log);
    if(!pool.open()){NativePlaybackError="Live decoder memory could not be allocated";return false;}
#endif
    smarttube::Request request;request.httpGet=true;request.url=source.liveUrl;request.userAgent=source.agent;std::string master,error;smarttube::LiveHlsVariant variant;smarttube::LiveHlsDiagnostics diagnostic;
    std::vector<smarttube::LiveHlsVariant> playlists;
    bool ok=true;
    if(sample){
        ok=smarttube::selectLiveHls(LiveSamplePlaylist::master(sample->height),LiveSamplePlaylist::origin,source.height,60,variant,error,&diagnostic,"original",true)
            && variant.url==sample->playlistUrl() && variant.width==sample->width && variant.height==sample->height && variant.fps==sample->fps;
        log("native_live_sample start=1 width=%u height=%u fps=%u bytes=%zu",variant.width,variant.height,variant.fps,sample->bytes);
    }else ok=(preparedMaster && !preparedMaster->empty() ? true : ytFetch(request,master,log,nullptr,smarttube::LiveHlsMediaLimit,nullptr,nullptr,10)) && smarttube::selectLiveHls(preparedMaster && !preparedMaster->empty()?*preparedMaster:master,request.url,networkTest?2160u:livePlaylistLimit(source.height),60,variant,error,&diagnostic,"original",true,&playlists);
    log("native_live_selection ok=%d variants=%u accepted=%u height=%u fps=%u external_audio=%d",ok,diagnostic.variants,diagnostic.accepted,variant.height,variant.fps,!variant.audioUrl.empty());
    if(networkTest && ok && (!variant.vp9 || variant.width!=3840 || variant.height!=2160)){
        log("native_live_network_test source_mismatch=1 height=%u vp9=%d",variant.height,variant.vp9);
        return false;
    }
    if(!ok){NativePlaybackError=error.empty()?"Unable to load live broadcast manifest":error;return false;}
    LiveAdaptiveVideo adaptive;
    const unsigned playlistEdge=std::min(variant.width,variant.height);
#ifdef PSTUBE_NATIVE_BETA_UI
    NativeLivePlaylistHeight=playlistEdge;
#endif
    bool manual=false;
    if(!sample && !networkTest){
        NativeFormats.rows.clear();
        for(const auto& listed:playlists){
            if(std::min(listed.width,listed.height)>1080)continue;
            auto format=playlistFormat(listed);
            NativeFormats.add(format);
            if(format==NativeFormats.choice){variant=listed;manual=true;}
        }
        auto consider=[&](const LiveAdaptiveVideo& track){
            if(track.url.empty())return;
            auto format=liveFormat(track);
            NativeFormats.add(format);
            if(format==NativeFormats.choice && !(format==NativeFormats.verification) && !NativeFormats.segmentRefused(format)){adaptive=track;manual=true;}
        };
        for(const auto& track:source.liveTracks)consider(track);
        consider(source.directLive);consider(source.intermediateLive);
        consider(source.adaptiveLive);

        log("native_live_format_menu broadcast=%.11s rows=%zu highest=%u",source.metadata.id.c_str(),NativeFormats.rows.size(),
            NativeFormats.rows.empty()?0:NativeFormats.rows.front().edge());
        if(!manual && !NativeFormats.choice.automatic())
            NativeFormats.fallback("Requested format unavailable. Using Automatic.");
    }
    const auto audioRole=variant.audioUrl.empty() || variant.audioUrl==variant.url?LiveReaderRole::MuxedAudio:LiveReaderRole::SeparateAudio;
    if(!manual && !NativeFormats.segmentRefused(liveFormat(source.adaptiveLive)) && preferLiveVideo(source.adaptiveLive,playlistEdge,variant.fps,variant.vp9,unsigned(source.height)))
        adaptive=source.adaptiveLive;
    const VideoFormat playing=adaptive.url.empty()?playlistFormat(variant):liveFormat(adaptive);
    if(!adaptive.url.empty()){
        if(adaptiveAttempted)*adaptiveAttempted=true;
        if(variant.audioUrl.empty())variant.audioUrl=variant.url;
        variant.width=adaptive.width;variant.height=adaptive.height;variant.frameRate=adaptive.fps;variant.fps=adaptive.fps;variant.vp9=adaptive.vp9;variant.hevc=adaptive.hevc;
    }
    log("native_live_source playlist_edge=%u adaptive_offered=%u adaptive_selected=%d",playlistEdge,source.adaptiveLive.quality(),!adaptive.url.empty());
    NativeHlsInput audioInput(api,log),input(api,log);
    NativeSelectedLiveHeight=std::min(variant.width,variant.height);
    refresh.prioritizeListedQuality(source.awaitingLiveHeight,NativeSelectedLiveHeight,unsigned(source.height));
    // With grouped fMP4 samples, a single demux worker can fill the frame queue
    // before reaching AAC. Independent readers share one bounded network transfer.
    const bool shareMuxed=(variant.vp9 || variant.hevc) && variant.audioUrl.empty();
    const bool separate=shareMuxed || !variant.audioUrl.empty();
    Audio audio(log,clockUs);audio.configureSampleClock(true);audio.configureCapacity(64);NativeLiveDecoder decoder(api,input,audio,log,separate?1:0),audioDecoder(api,audioInput,audio,log,2);auto& audioTrack=separate?audioDecoder:decoder;audioTrack.deferAudioStart=true;audioTrack.setAudioAnchor(&decoder.firstVideoStamp);
    presenter.resetMetrics();presenter.configurePlayerUi(true,0,NativeSelectedLiveHeight,variant.fps?variant.fps:30,0);presenter.setBetaDuration(0);presenter.updateBetaVideo(source.metadata);presenter.setLiveVideo(true,variant.vp9,variant.hevc);
    decoder.advertisedFps=variant.fps;
    decoder.videoCodec=variant.hevc?AV_CODEC_ID_HEVC:variant.vp9?AV_CODEC_ID_VP9:AV_CODEC_ID_H264;
    const bool compactQueue=!sample && variant.vp9 && !variant.audioUrl.empty() && NativeSelectedLiveHeight>1080;
    const bool highRate=adaptive.highRateNumberedVp9();
    if(compactQueue){
        decoder.videoThreadLimit=recovering?1:2;
        if(highRate && !recovering){
#ifdef PSTUBE_NATIVE_ALLOC_AUDIT
            if(liveAllocationPool.capacity()>=256u*1024*1024)
#endif
                decoder.videoThreadLimit=4;
        }
        decoder.startupAudio=&audioDecoder;
        log("native_live_uhd_memory threads=%u queue_pictures=6 recovery=%d",decoder.videoThreadLimit,recovering);
    }
    for(const auto& detail:diagnostic.details)log("native_live_variant %s",detail.c_str());
    LiveMasterRefresh* refreshReader=!manual && upgradeMaster && currentLimit && !sample && !networkTest?&refresh:nullptr;
    ok=decoder.configureResolution(variant.width?variant.width:1920,variant.height?variant.height:1080,compactQueue) && audio.open() && (!shareMuxed || input.shareWith(audioInput)) && input.start(variant.url,source.agent,adaptive,sample,refreshReader) && (variant.audioUrl.empty() || audioInput.start(variant.audioUrl,source.agent,{},nullptr,refreshReader,audioRole)) && decoder.start() && (!separate || audioDecoder.start());uint64_t displayed=0,dropped=0,trimmedBeforeAudio=0,polls=0,lastSyncLog=0,deadline=clockUs()+20000000;bool stopped=false;
    const bool guardClock=!sample && !variant.audioUrl.empty();
    uint64_t emptySince=0,holdSince=0,preparingSince=0;
    unsigned holds=0;
    uint64_t lastResume=0,refillReadySince=0;
    size_t reserveBytes=0;
    while(ok){if(input.interrupted.load() || audioInput.interrupted.load() || clockUs()>deadline){
            if(interrupted)*interrupted=true;
            log("native_live_interrupted video_network=%d audio_network=%d watchdog=%d displayed=%llu",input.interrupted.load(),audioInput.interrupted.load(),clockUs()>deadline,(unsigned long long)displayed);
            ok=false;break;
        }SceVideodec2OutputInfo picture{};int64_t stamp=0;bool ready=decoder.front(picture,stamp);
        if(!sample && !networkTest && MediaControlPoll && audioTrack.audioStarted.load()){uint64_t pollStart=clockUs();int result=MediaControlPoll(MediaControlContext,audio,log,polls++);deadline+=clockUs()-pollStart;if(result){action=result;stopped=result>0;ok=result>0;break;}}
        else if(NativeReadMenu){uint32_t keys=0;if(!NativeReadMenu(NativeReadMenuContext,keys)){ok=false;break;}if(keys&(PS5_PAD_BUTTON_CIRCLE|PS5_PAD_BUTTON_OPTIONS)){action=1;stopped=true;break;}}
        if(refreshReader && NativeFormats.choice.automatic()){
            // A pending SABR offer does not freeze the playing source's direct-track inventory.
            if(trackRecheck &&
               trackRecheck->poll(NativeSelectedLiveHeight,variant.fps,variant.vp9,*currentLimit,NativeLiveWatchedUs)){stopped=true;break;}
            if(NativeSelectedLiveHeight<livePlaylistLimit(*currentLimit)){
                if(trackRecheck)refresh.scheduleReplacement(request,trackRecheck->replacementPlaylist,log,NativeLiveWatchedUs);
                refresh.schedule(request,log,NativeLiveWatchedUs);
            }
            if(refresh.takeUpgrade(variant,livePlaylistLimit(*currentLimit),*upgradeMaster,NativeLiveWatchedUs)){
                if(trackRecheck)trackRecheck->upgradedPlaylistOrigin=refresh.request.url;
                stopped=true;break;
            }
        }
        if(decoder.packetOutOfMemory.load() || audioTrack.packetOutOfMemory.load()){
            if(compactQueue && !recovering && !displayed){
                log("native_live_packet_memory track=%s",audioTrack.packetOutOfMemory.load()?"audio":"video");
                retryMaster=preparedMaster && !preparedMaster->empty()?*preparedMaster:master;
            }
            ok=false;
            break;
        }
        if(audioTrack.failed.load() && !audioTrack.audioPrepared.load()){if(audioTrack.packetOutOfMemory.load())continue;ok=false;break;}
        if(ready && audioTrack.audioPrepared.load() && !audioTrack.audioStarted.load() && stamp<audioTrack.audioOrigin.load()){decoder.pop();++trimmedBeforeAudio;continue;}
        if(guardClock){
            uint64_t now=clockUs();
            if(ready && audioTrack.audioPrepared.load() && !audioTrack.audioStarted.load() && !decoder.done.load()){
                if(!preparingSince)preparingSince=now;
                // Allow a small initial reserve without waiting for a whole slow segment.
                bool inputReady=highRate?input.hasReserve(adaptive.startupReserve()):(input.completedSegments.load());
                bool reserve=decoder.bufferedPictures()>=6 && inputReady;
                if(!reserve && now-preparingSince<(highRate?2500000u:600000u)){sceKernelUsleep(1000);continue;}
            }
            if(displayed && audioTrack.audioStarted.load()){
                if(!ready && !decoder.done.load()){
                    if(!emptySince)emptySince=now;
                    if(!holdSince && now-emptySince>=50000){
                        audio.setVideoBuffering(true);holdSince=now;++holds;refillReadySince=0;
                        reserveBytes=highRate?adaptive.startupReserve():lastResume && now-lastResume<20000000 && adaptive.url.empty()
                            ?std::min(variant.bandwidth/8,1024u*1024u):0;
                        log("native_live_video_wait event=%u",holds);
                    }
                }else emptySince=0;
                if(holdSince){
                    unsigned pictures=decoder.bufferedPictures();
                    if(pictures<6 && !decoder.done.load()){sceKernelUsleep(1000);continue;}
                    if(!refillReadySince)refillReadySince=now;
                    if(reserveBytes && now-refillReadySince<1200000 && !decoder.done.load() && !input.hasReserve(reserveBytes)){
                        sceKernelUsleep(1000);continue;
                    }
                    audio.setVideoBuffering(false);lastResume=now;
                    log("native_live_video_resume event=%u waited_ms=%llu pictures=%u reserve_bytes=%zu",holds,(unsigned long long)((now-holdSince)/1000),pictures,reserveBytes);
                    holdSince=0;
                }
            }
        }
        if(ready && audioTrack.audioPrepared.load() && !audioTrack.audioStarted.load()){log("native_live_sync_start video_pts_us=%lld audio_pts_us=%lld delta_us=%lld",(long long)stamp,(long long)audioTrack.audioOrigin.load(),(long long)(stamp-audioTrack.audioOrigin.load()));ok=audio.start();audioTrack.audioStarted=ok;log("native_live_audio_gate video_ready=1 started=%d",ok);if(!ok)break;}
        if(!ready || !audioTrack.audioStarted.load()){if(decoder.done.load()){if(decoder.packetOutOfMemory.load())continue;if(!ready && decoder.bufferedPictures())continue;ok=displayed>0 && !decoder.failed.load() && (adaptive.url.empty() || input.sabrEnded.load());break;}if(clockUs()>deadline){ok=false;break;}sceKernelUsleep(1000);continue;}
        int64_t origin=audioTrack.audioOrigin.load();if(origin<0 || stamp<origin){decoder.pop();continue;}uint64_t relative=uint64_t(stamp-origin),media=0;
        bool haveClock=audio.clockSnapshot(media);if(!haveClock){if(clockUs()>deadline || audio.unhealthy()){ok=false;break;}sceKernelUsleep(1000);continue;}
        if(relative+150000<media){decoder.pop();++dropped;continue;}
        if(media<relative){if(clockUs()-lastSyncLog>2000000){lastSyncLog=clockUs();log("native_live_sync_wait relative_us=%llu audio_us=%llu",(unsigned long long)relative,(unsigned long long)media);}sceKernelUsleep(1000);continue;}
        if(sample && (picture.width!=sample->width || picture.height!=sample->height)){ok=false;break;}
        if(networkTest && (picture.width!=3840 || picture.height!=2160)){ok=false;break;}
        presenter.setPlayerTime(int64_t(relative));presenter.setTarget(clockUs());ok=presenter.frame(picture);decoder.pop();if(ok){
            if(!displayed){
                NativeFormats.playing=playing;
                if(playing==NativeFormats.verification)NativeFormats.setVerification({},0);
            }
            if(!displayed)log("native_live_presented codec=%s width=%u height=%u transport=%s broadcast=%.16s hls_edge=%u awaiting_verification=%u",
                variant.vp9?"VP9":variant.hevc?"HEVC":"AVC",picture.width,picture.height,
                sample?"fixture-HLS":adaptive.sabr.itag?"SABR":!adaptive.dashMedia.empty()?"DASH":adaptive.url.empty()?"HLS":"numbered",source.metadata.id.c_str(),playlistEdge,source.awaitingLiveHeight);
            int64_t position=int64_t(relative),delta=position-NativeLivePositionUs;
            if(displayed && delta>0 && delta<=1000000)NativeLiveWatchedUs+=delta;
            NativeLivePositionUs=position;++displayed;deadline=clockUs()+20000000;
            if(networkTest && NativeLiveWatchedUs>=10000000)break;
        }
    }
    if(interrupted && (input.interrupted.load() || audioInput.interrupted.load()))*interrupted=true;
    // Mark both decoders before waking their blocked reads during normal teardown.
    decoder.cancelled=true;if(separate)audioDecoder.cancelled=true;
    audioInput.cancel();input.cancel();decoder.finish();if(separate)audioDecoder.finish();input.finish();audioInput.finish();if(highRate)input.reportWaits();NativeLiveVerificationStatus=std::max(input.verificationStatus,audioInput.verificationStatus);
    if(NativeLiveVerificationStatus>=2)NativeFormats.setVerification(playing,NativeLiveVerificationStatus);
    if(!displayed && !action && input.firstSegmentRefused){
        NativeFormats.markSegmentRefused(playing);
        if(playing==NativeFormats.choice)NativeFormats.fallback("Video segment refused (HTTP 403). Using Automatic.");
        if(interrupted)*interrupted=false;
        log("native_live_first_segment_refused broadcast=%.11s width=%u height=%u delivery=%d status=403",source.metadata.id.c_str(),playing.width,playing.height,int(playing.delivery));
    }
    bool closed=audio.finish(false);presenter.setLiveVideo(false);
    if(networkTest){
        ok=ok && (stopped || (NativeLiveWatchedUs>=10000000 && audioTrack.audioStarted.load()));
        log("native_live_network_test ok=%d stopped=%d pictures=%llu dropped_late=%llu trimmed_before_audio=%llu played_us=%lld audio=%d",ok && closed,stopped,(unsigned long long)displayed,(unsigned long long)dropped,(unsigned long long)trimmedBeforeAudio,(long long)NativeLiveWatchedUs,audioTrack.audioStarted.load());
    }
    if(sample && !stopped){
        // Each diagnostic clip contains six one-second fragments. Allow minor
        // startup trimming, but flag early EOF or a missing audio clock.
        ok=ok && audioTrack.audioStarted.load() && NativeLivePositionUs>=5000000 && displayed>=sample->fps*5;
    }
    if(sample)log("native_live_sample end=1 width=%u height=%u displayed=%llu late=%llu audio_started=%d stopped=%d",variant.width,variant.height,(unsigned long long)displayed,(unsigned long long)dropped,audioTrack.audioStarted.load(),stopped);log("native_live_playback_result ok=%d stopped=%d pictures=%llu dropped_late=%llu trimmed_before_audio=%llu action=%d",ok,stopped,(unsigned long long)displayed,(unsigned long long)dropped,(unsigned long long)trimmedBeforeAudio,action);if(!ok)NativePlaybackError="Live playback interrupted. Select the broadcast again to reconnect.";return ok && closed && (displayed || stopped);
}
template<class Presenter,class Audio=MediaPcm> inline bool playNativeLive(DecoderApi& api,Presenter& presenter,const YouTubeSelection& source,Log log,uint64_t (*clockUs)(),int& action,const std::string* preparedMaster=nullptr,bool* adaptiveAttempted=nullptr,bool* interrupted=nullptr,const LiveDecoderSample* sample=nullptr,std::string* upgradeMaster=nullptr,const unsigned* currentLimit=nullptr,bool networkTest=false,LiveTrackRecheck* trackRecheck=nullptr){
    std::string retryMaster;
    bool ok=playNativeLiveOnce<Presenter,Audio>(api,presenter,source,log,clockUs,action,preparedMaster,
        adaptiveAttempted,interrupted,sample,upgradeMaster,currentLimit,networkTest,false,retryMaster,trackRecheck);
    if(ok || action || retryMaster.empty())return ok;
    // Both workers and their picture buffers have been released. Reopen the same
    // rendition and read a fresh segment with its initialization data.
    log("native_live_memory_restart cause=packet_enomem before_first_present=1");
    std::string unused;
    ok=playNativeLiveOnce<Presenter,Audio>(api,presenter,source,log,clockUs,action,&retryMaster,
        adaptiveAttempted,interrupted,sample,upgradeMaster,currentLimit,networkTest,true,unused,trackRecheck);
    if(ok)NativePlaybackError.clear();
    return ok;
}
}
