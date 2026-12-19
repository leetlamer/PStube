#pragma once
#include "live_adaptive.h"

namespace pstube_native {
// One demuxer owns each reader. Chunk views live in the caller's direct-memory
// buffer until FFmpeg has consumed the complete validated response.
class VodSabrInput {
    const LiveAdaptiveVideo* route=nullptr;
    std::string endpoint,cookie;
    bool audio=false,initialized=false,ended=false;
    uint64_t nextMs=0,requestNumber=0,lastSequence=UINT64_MAX;
    SabrPosition first,last;
    std::vector<std::string_view> chunks;
    size_t chunkIndex=0;
    Log log=nullptr;
    std::unique_ptr<CURL, decltype(&curl_easy_cleanup)> connection{nullptr,curl_easy_cleanup};
    struct Buffer {
        char* bytes=nullptr;
        size_t capacity=0,size=0;
        static size_t append(char* bytes,size_t size,size_t count,void* context){
            auto& b=*static_cast<Buffer*>(context);
            if(size && count>(b.capacity-b.size)/size)return 0;
            const size_t n=size*count;
            memcpy(b.bytes+b.size,bytes,n);b.size+=n;
            return n;
        }
    } buffer;

    int refill(std::atomic<bool>& stop,uint64_t& wire){
        chunks.clear();
        chunkIndex=0;
        for(unsigned attempt=0;attempt<5 && !stop.load();++attempt){
            if(ended)return last.valid?AVERROR_EOF:AVERROR(EIO);
            const auto& track=route->sabr;
            smarttube::Request request;
            request.url=sabrRequestUrl(endpoint,requestNumber++);
            if(request.url.empty())return AVERROR(EINVAL);
            request.userAgent=route->agent;
            request.contentType="application/x-protobuf";request.accept="application/vnd.yt-ump";
            request.body=sabrRequest(track,false,nextMs,last,cookie,audio,&first,initialized);
            buffer.size=0;
            std::string unused;
            long http=0;
            bool fetched=ytFetch(request,unused,log,&stop,buffer.capacity,Buffer::append,&buffer,12,
                                 nullptr,connection.get(),false,nullptr,nullptr,&http);
            wire+=buffer.size;
            if(stop.load())return AVERROR_EXIT;
            SabrReply reply;
            if(!fetched || !reply.parse({buffer.bytes,buffer.size},track,false,audio,true)){
                protectionStatus=reply.protectionStatus;
                startDenied=!audio && !initialized && !first.valid && !buffer.size && http==403 && !protectionStatus;
                log("vod_segment_error track=%s http=%ld bytes=%zu part=%u protection=%u",
                    audio?"audio":"video",http,buffer.size,reply.failurePart,reply.protectionStatus);
                return AVERROR(EIO);
            }
            if(!reply.cookie.empty())cookie=std::move(reply.cookie);
            const bool redirected=!reply.redirect.empty();
            if(redirected){
                if(!nativeGoogleMediaOrigin(reply.redirect))return AVERROR(EIO);
                endpoint=std::move(reply.redirect);
            }
            if(reply.lastVodSequence!=UINT64_MAX)lastSequence=reply.lastVodSequence;
            for(const auto& segment:reply.segments){
                if(!segment.wanted)continue;
                if(segment.init){
                    if(initialized)continue;
                    initialized=true;
                }else{
                    if(last.valid && segment.pos.sequence<=last.sequence)continue;
                    if(!initialized || (last.valid && (segment.pos.sequence!=last.sequence+1 ||
                                                       segment.pos.start<last.start)))return AVERROR_INVALIDDATA;
                    if(!first.valid){
                        first=segment.pos;
                        log("vod_segment_first track=%s itag=%u start_ms=%llu sequence=%llu",
                            audio?"audio":"video",audio?track.audioItag:track.itag,
                            (unsigned long long)first.start,(unsigned long long)first.sequence);
                    }
                    last=segment.pos;
                    nextMs=last.start+last.duration;
                }
                for(auto chunk:segment.chunks)if(!chunk.empty())chunks.push_back(chunk);
            }
            ended=reply.endOfTrack || (last.valid && last.sequence==lastSequence);
            if(!chunks.empty())return 0;
            if(!ended && !redirected){
                if(reply.backoff>3000)return AVERROR(EAGAIN);
                unsigned wait=unsigned(std::max<uint64_t>(100,reply.backoff));
                while(wait && !stop.load()){
                    unsigned step=std::min(wait,100u);
                    sceKernelUsleep(step*1000);
                    wait-=step;
                }
            }
        }
        return stop.load()?AVERROR_EXIT:AVERROR(EIO);
    }
public:
    bool startDenied=false;
    unsigned protectionStatus=0;
    static constexpr size_t VideoLimit=16u*1024*1024,AudioLimit=2u*1024*1024;
    bool open(const LiveAdaptiveVideo& offer,bool audioOnly,uint64_t startMs,void* memory,size_t capacity,Log trace){
        if(!memory || !capacity || capacity>VideoLimit || !offer.sabr.itag ||
           !offer.sabr.audioItag || !nativeGoogleMediaOrigin(offer.url))return false;
        connection.reset(curl_easy_init());
        if(!connection)return false;
        route=&offer;endpoint=offer.url;audio=audioOnly;nextMs=startMs;
        buffer={static_cast<char*>(memory),capacity,0};log=trace;
        return true;
    }
    static int read(void* context,uint8_t* output,int wanted,std::atomic<bool>& stop,uint64_t& wire){
        auto& self=*static_cast<VodSabrInput*>(context);
        if(wanted<=0)return AVERROR(EINVAL);
        if(stop.load())return AVERROR_EXIT;
        if(self.chunkIndex==self.chunks.size()){
            const int rc=self.refill(stop,wire);
            if(rc<0)return rc;
        }
        int copied=0;
        while(copied<wanted && self.chunkIndex<self.chunks.size()){
            auto& chunk=self.chunks[self.chunkIndex];
            size_t n=std::min(chunk.size(),size_t(wanted-copied));
            memcpy(output+copied,chunk.data(),n);
            copied+=int(n);chunk.remove_prefix(n);
            if(chunk.empty())++self.chunkIndex;
        }
        return copied;
    }
};
}
