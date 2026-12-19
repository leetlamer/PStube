#pragma once
#include "native_worker_attributes.h"
#include "native_buffer_policy.h"
#include <memory>
#include <new>
namespace pstube_native {
class VideoPacketStream {
    static constexpr unsigned Slots=256;unsigned capacity=16;size_t budgetBytes=16u*1024*1024,packetLimit=1024*1024,tailOffset=0,usedBytes=0,peakBytes=0;uint64_t (*clockUs)()=nullptr;uint64_t frontWaits=0,frontWaitUs=0,maxFrontWaitUs=0;
    DecoderApi& api;Log log;HttpRangeReader& reader;AVFormatContext* format;AVPacket* packet;int track;
    DirectBlock memory;pthread_mutex_t mutex=PTHREAD_MUTEX_INITIALIZER;pthread_cond_t changed=PTHREAD_COND_INITIALIZER;pthread_t thread{};
    bool running=false,stopped=false,ended=false,failed=false;unsigned head=0,count=0,highwater=0;uint64_t produced=0,consumed=0;
    static uint64_t fingerprint(const uint8_t* bytes,size_t size){uint64_t hash=1469598103934665603ull;for(size_t i=0;i<size;++i){hash^=bytes[i];hash*=1099511628211ull;}return hash;}
    struct Entry{size_t bytes=0,offset=0,charge=0;int64_t pts=-1;uint64_t hash=0;};
    std::unique_ptr<Entry[]> entries;
    int64_t windowUs=0;
    bool producerBlocked=false,reported=false,deniedTail=false;
    bool drainDenial=false,cleanEof=false;
    bool fullWindow(int64_t pts) const {
        if (!windowUs || !count || entries[head].pts<0 || pts<entries[head].pts) return false;
        return pts-entries[head].pts >= windowUs;
    }
    static void* entry(void* opaque){static_cast<VideoPacketStream*>(opaque)->work();return nullptr;}
    void work(){bool ok=true;for(;;){pthread_mutex_lock(&mutex);bool stop=stopped;pthread_mutex_unlock(&mutex);if(stop)break;
        if(MediaSerializeAudioParser){++MediaParserWaiters;pthread_mutex_lock(&MediaAudioParserMutex);--MediaParserWaiters;}if(MediaSerializeVideoAudio)pthread_mutex_lock(&MediaVideoAudioMutex);int rc=av_read_frame(format,packet);if(MediaSerializeVideoAudio)pthread_mutex_unlock(&MediaVideoAudioMutex);if(MediaSerializeAudioParser)pthread_mutex_unlock(&MediaAudioParserMutex);
        // A demuxer can return a partial packet together with a transport error.
        if(rc>=0 && drainDenial && reader.videoRangeDenied()){ok=false;break;}
        if(rc<0){log("video_stream_demux_end rc=%d eof=%d produced=%llu reader_healthy=%d",rc,rc==AVERROR_EOF,(unsigned long long)produced,reader.healthy());ok=rc==AVERROR_EOF;cleanEof=ok && reader.healthy() && !reader.videoRangeDenied();break;}if(packet->stream_index==track){int64_t pts=packet->pts==AV_NOPTS_VALUE?-1:av_rescale_q(packet->pts,format->streams[track]->time_base,AVRational{1,1000000});
            ok=push(packet->data,packet->size,pts,true);}av_packet_unref(packet);if(!ok)break;}
        av_packet_unref(packet);
        pthread_mutex_lock(&mutex);
        // The failed range contributed no bytes. Already queued packets passed
        // validation and retain their normal fingerprint and timestamp checks.
        if(!stopped && drainDenial && reader.videoRangeDenied()){
            deniedTail=count>0;
            failed=!deniedTail;
            log("vod_denied_tail queued=%u",count);
        }else if(!stopped && !ok)failed=true;
        ended=true;
        pthread_cond_broadcast(&changed);
        pthread_mutex_unlock(&mutex);
    }
public:
    VideoPacketStream(DecoderApi& a,Log l,HttpRangeReader& r,AVFormatContext* f,AVPacket* p,int t,uint64_t (*timer)()=nullptr):clockUs(timer),api(a),log(l),reader(r),format(f),packet(p),track(t){}
    bool configureBuffer(unsigned packets,size_t packetBytes,size_t maximumPacket=0){if(running || memory.address || packets<16 || packets>Slots || packetBytes<1024u*1024 || packetBytes>8u*1024*1024 || (maximumPacket && (maximumPacket<packetBytes || maximumPacket>8u*1024*1024)))return false;capacity=packets;budgetBytes=packets*packetBytes;packetLimit=maximumPacket?maximumPacket:packetBytes;return true;}
    void allowDeniedTail(){if(!running)drainDenial=true;}
    bool configurePlayback(const NativeBufferProfile& profile,unsigned fps) {
        if(running || memory.address || fps<1 || fps>120)return false;
        // Allow hidden VP9 packets in addition to the visible frames.
        capacity=std::max(1536u,2*fps*profile.seconds+32);
        budgetBytes=size_t(profile.videoMiB)*1024*1024;
        packetLimit=8u*1024*1024;
        windowUs=int64_t(profile.seconds)*1000000;
        return true;
    }
    int refillReadiness(unsigned minimum){pthread_mutex_lock(&mutex);int state=failed || stopped?-1:count>=minimum || (producerBlocked && count) || (count && usedBytes+packetLimit>memory.size) || ended?1:0;pthread_mutex_unlock(&mutex);return state;}
    bool prebuffer(unsigned packets){if(!clockUs || !running || !packets || packets>capacity)return false;uint64_t until=clockUs()+30000000;while(clockUs()<until){pthread_mutex_lock(&mutex);bool ready=count>=packets || (producerBlocked && count) || (ended && produced) || (count && usedBytes+packetLimit>memory.size);bool bad=stopped || failed || (ended && !produced);unsigned n=count;pthread_mutex_unlock(&mutex);if(bad)return false;if(ready){log("video_stream_prebuffer packets=%u target=%u",n,packets);return true;}sceKernelUsleep(500);}log("video_stream_prebuffer_timeout target=%u",packets);return false;}
    bool open(){entries.reset(new(std::nothrow) Entry[capacity]);if(!entries)return false;memory.size=budgetBytes;int rc=api.allocateDirect(0,api.directLimit(),memory.size,0x4000,12,&memory.offset);if(rc){memory.offset=-1;log("video_stream_allocate rc=0x%08x",static_cast<unsigned>(rc));return false;}
        rc=api.mapDirect(&memory.address,memory.size,0x33,0,memory.offset,0x4000);log("video_stream_buffer bytes=%zu slots=%u packet_cap=%zu packed_fifo=1 map_rc=0x%08x",memory.size,capacity,packetLimit,static_cast<unsigned>(rc));return !rc && memory.address;}
    bool push(const uint8_t* bytes,size_t size,int64_t pts,bool runningProducer=false){if(!memory.address || !bytes || !size || size>packetLimit){log("video_stream_packet_rejected bytes=%zu cap=%zu",size,packetLimit);return false;}
        uint64_t hash=fingerprint(bytes,size);size_t rounded=(size+63)&~size_t(63);pthread_mutex_lock(&mutex);
        auto charge=[&](){return rounded+(tailOffset+rounded>memory.size?memory.size-tailOffset:0);};
        while(!stopped && (count==capacity || charge()>memory.size-usedBytes || (runningProducer && fullWindow(pts)))) {
            producerBlocked=true;
            pthread_cond_wait(&changed,&mutex);
        }
        producerBlocked=false;if(stopped){pthread_mutex_unlock(&mutex);return false;}unsigned slot=(head+count)%capacity;
        size_t reserved=charge();if(tailOffset+rounded>memory.size)tailOffset=0;size_t offset=tailOffset;tailOffset=(tailOffset+rounded)%memory.size;usedBytes+=reserved;peakBytes=std::max(peakBytes,usedBytes);
        memcpy(static_cast<uint8_t*>(memory.address)+offset,bytes,size);entries[slot]={size,offset,reserved,pts,hash};if(produced<32)log("video_stream_packet index=%llu bytes=%zu pts_us=%lld fnv64=%016llx",(unsigned long long)produced,size,(long long)pts,(unsigned long long)hash);++count;++produced;
        if(windowUs && pts>=0)NativeBufferedVideoUs.store(std::max(pts,NativeBufferedVideoUs.load(std::memory_order_relaxed)),std::memory_order_relaxed);
        if(count>highwater)highwater=count;pthread_cond_broadcast(&changed);pthread_mutex_unlock(&mutex);return true;}
    bool start(){const auto* attr=nativeWorkerAttributes.get();int rc=attr?pthread_create(&thread,attr,entry,this):ENOMEM;running=!rc;log("video_stream_producer_start rc=%d",rc);return running;}
    bool front(const uint8_t*& bytes,size_t& size,int64_t& pts){pthread_mutex_lock(&mutex);uint64_t begin=clockUs?clockUs():0;bool waited=!count;while(!count && !ended && !stopped)pthread_cond_wait(&changed,&mutex);if(waited && clockUs){uint64_t us=clockUs()-begin;++frontWaits;frontWaitUs+=us;if(us>maxFrontWaitUs)maxFrontWaitUs=us;}
        if(deniedTail && !count && !stopped)failed=true;
        bool ok=count && !failed && !stopped;if(ok){bytes=static_cast<const uint8_t*>(memory.address)+entries[head].offset;size=entries[head].bytes;pts=entries[head].pts;uint64_t actual=fingerprint(bytes,size);if(actual!=entries[head].hash){log("video_stream_integrity_error consumed=%llu expected=%016llx actual=%016llx",(unsigned long long)consumed,(unsigned long long)entries[head].hash,(unsigned long long)actual);failed=true;ok=false;}}pthread_mutex_unlock(&mutex);return ok;}
    void pop(){pthread_mutex_lock(&mutex);if(count){usedBytes-=entries[head].charge;head=(head+1)%capacity;--count;++consumed;if(!count){tailOffset=0;usedBytes=0;}}pthread_cond_broadcast(&changed);pthread_mutex_unlock(&mutex);}
    bool cleanEnd(){pthread_mutex_lock(&mutex);bool ok=ended && !failed && !stopped && !deniedTail && !count;pthread_mutex_unlock(&mutex);return ok;}
    // Read only after the producer has joined.
    bool reachedCleanEof()const{return !running && cleanEof;}
    bool finish(){pthread_mutex_lock(&mutex);stopped=true;pthread_cond_broadcast(&changed);pthread_mutex_unlock(&mutex);reader.cancel();if(running){pthread_join(thread,nullptr);running=false;}
        if(reported)return !failed;reported=true;log("video_stream_byte_usage peak=%zu limit=%zu packet_limit=%zu",peakBytes,memory.size,packetLimit);log("video_stream_result ok=%d produced=%llu consumed=%llu highwater=%u capacity=%u front_waits=%llu front_wait_us=%llu max_front_wait_us=%llu",!failed,(unsigned long long)produced,(unsigned long long)consumed,highwater,capacity,(unsigned long long)frontWaits,(unsigned long long)frontWaitUs,(unsigned long long)maxFrontWaitUs);return !failed;}
    bool close(){bool ok=true;if(memory.address){int rc=api.unmap(memory.address,memory.size);ok=!rc;memory.address=nullptr;}if(memory.offset>=0){int rc=api.releaseDirect(memory.offset,memory.size);ok=ok && !rc;memory.offset=-1;}return ok;}
    ~VideoPacketStream(){finish();close();if(windowUs)NativeBufferedVideoUs.store(-1,std::memory_order_relaxed);pthread_cond_destroy(&changed);pthread_mutex_destroy(&mutex);}
};
}
