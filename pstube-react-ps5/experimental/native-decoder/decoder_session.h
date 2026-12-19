#pragma once
#include "native_contract.h"
#include "native_media_gate.h"
#include "cache_transfer.h"
#include "frame_guard.h"
#include <string.h>
#include <limits.h>
#ifdef PSTUBE_REGISTERED_TITLE
extern "C" int sceKernelUsleep(unsigned);
#endif
namespace pstube_native {
using Log = void(*)(const char*, ...);
struct DecoderApi {
    decltype(&sceVideodec2QueryComputeMemoryInfo) queryCompute = nullptr;
    decltype(&sceVideodec2AllocateComputeQueue) allocateQueue = nullptr;
    decltype(&sceVideodec2ReleaseComputeQueue) releaseQueue = nullptr;
    decltype(&sceVideodec2QueryDecoderMemoryInfo) queryDecoder = nullptr;
    decltype(&sceVideodec2CreateDecoder) createDecoder = nullptr;
    decltype(&sceVideodec2DeleteDecoder) deleteDecoder = nullptr;
    decltype(&sceVideodec2Reset) reset = nullptr;
    decltype(&sceVideodec2Decode) decode = nullptr;
    decltype(&sceVideodec2Flush) flush = nullptr;
    int64_t (*directLimit)() = nullptr;
    int (*allocateDirect)(int64_t,int64_t,size_t,size_t,int,int64_t*) = nullptr;
    int (*mapDirect)(void**,size_t,int,int,int64_t,size_t) = nullptr;
    int (*releaseDirect)(int64_t,size_t) = nullptr;
    int (*unmap)(void*,size_t) = nullptr;
    int (*mapFlexible)(void**,size_t,int,int,const char*) = nullptr;
    int (*releaseFlexible)(void*,size_t) = nullptr;
    bool complete() const {
        return queryCompute && allocateQueue && releaseQueue && queryDecoder &&
            createDecoder && deleteDecoder && reset && decode && flush &&
            directLimit && allocateDirect && mapDirect && releaseDirect && unmap &&
            mapFlexible && releaseFlexible;
    }
};
inline bool alignSize(uint64_t value, size_t cap, size_t& result) {
    if (value > cap || value > SIZE_MAX - 0x3fff) return false;
    result = (static_cast<size_t>(value) + 0x3fff) & ~size_t(0x3fff);
    return result <= cap;
}
struct DirectBlock { void* address = nullptr; int64_t offset = -1; size_t size = 0; };
struct DecodeMetrics {
    uint64_t calls=0, flushCalls=0, pictures=0, totalUs=0, maxUs=0, over60=0, over30=0;
    void record(uint64_t elapsed,bool flush=false) {
        if(flush) ++flushCalls;else ++calls;totalUs+=elapsed;if(elapsed>maxUs) maxUs=elapsed;
        if(elapsed>16667) ++over60;if(elapsed>33334) ++over30;
    }
};
class DecoderSession {
    DecoderApi api; Log log;
    uint64_t (*clockUs)() = nullptr;
    DecodeMetrics metrics;uint64_t videoGateWaitUs=0;
    bool (*consumer)(void*,const SceVideodec2OutputInfo&)=nullptr;
    void* consumerContext=nullptr;
    DirectBlock compute, gpu, shared, input, frames;
    void* cpu = nullptr; size_t cpuSize = 0, frameSize = 0;
    void* queue = nullptr; void* decoder = nullptr;
    SceVideodec2DecoderConfigInfo config{};
    bool cacheTransfers=false;uint64_t cacheTransferUs=0,cacheTransferBytes=0,cacheTransferCalls=0;
    int dpbFrames=-1;bool progressiveOptimization=true;bool unwrittenGuard=false;unsigned untouchedOutputs=0,guardChecks=0;
    unsigned outputSlots=8;bool noOutputReuse=false;
    unsigned frameSlot = 0,unacceptedPictures=0,otherSlotPictures=0,ownershipCount=0;
    struct Ownership {unsigned sequence=0,accepted=0,supplied=0;int returned=-1;} ownership[32]{};
    bool checkUnwritten(const SceVideodec2FrameBuffer& fb,const SceVideodec2OutputInfo& out,bool& untouched){untouched=false;if(!unwrittenGuard || !out.valid)return true;
        if(out.buffer!=fb.buffer || out.error || out.picture_count!=1 || out.codec!=config.codec_type || !out.width || !out.height || (out.width&1) || (out.height&1) || out.width>(unsigned)config.max_width || out.height>(unsigned)config.max_height || out.pitch<out.width || out.pitch>8192 || (config.profile==2 ? out.pitch_bytes!=2*out.pitch : (out.pitch_bytes && out.pitch_bytes!=out.pitch)) || (config.profile!=2 && out.frame_format) || uint64_t(out.pitch_bytes?out.pitch_bytes:out.pitch)*out.height*3/2>out.buffer_size || uint64_t(out.pitch_bytes?out.pitch_bytes:out.pitch)*out.height*3/2>frameSize)return false;
        if(!transfer(fb.buffer,frameSize))return false;
        const auto* bytes=static_cast<const uint8_t*>(fb.buffer);
        const size_t sampleBytes=config.profile==2?2u:1u;
        untouched=untouchedPlanes(bytes,out.width*sampleBytes,out.pitch*sampleBytes,out.height*3/2);
        if(++guardChecks==1)log("decoder_write_inspection untouched=%d active_bytes=%llu pitch_bytes=%zu",
            untouched,(unsigned long long)(uint64_t(out.width)*out.height*3/2*sampleBytes),out.pitch*sampleBytes);
        if(untouched){++untouchedOutputs;if(untouchedOutputs<=16)log("decoder_unwritten_output count=%u active_bytes=%llu allocation_bytes=%zu padding_excluded=1",untouchedOutputs,(unsigned long long)(uint64_t(out.width)*out.height*3/2),frameSize);}return true;}
    bool transfer(const void* address,size_t bytes){if(!cacheTransfers)return true;uint64_t begin=clockUs?clockUs():0;bool ok=transferNativeCache(address,bytes);if(clockUs)cacheTransferUs+=clockUs()-begin;++cacheTransferCalls;cacheTransferBytes+=bytes;return ok;}
    bool direct(DirectBlock& b, size_t size) {
        if (!size) return true;
        b.size = size;
        int rc = api.allocateDirect(0,api.directLimit(),size,0x4000,12,&b.offset);
        log("allocate_direct bytes=%llu rc=0x%08x",(unsigned long long)size,(unsigned)rc);
        if (rc != 0) { b.offset = -1; return false; }
        rc = api.mapDirect(&b.address,size,0x33,0,b.offset,0x4000);
        log("map_direct rc=0x%08x",(unsigned)rc);
        return rc == 0 && b.address;
    }
    void freeBlock(DirectBlock& b) {
        if (b.address) log("unmap_direct rc=0x%08x",(unsigned)api.unmap(b.address,b.size));
        if (b.offset >= 0) log("release_direct rc=0x%08x",(unsigned)api.releaseDirect(b.offset,b.size));
        b = {};
    }
    bool prepareCompute(SceVideodec2ComputeMemoryInfo& cm) {
        cm = {}; cm.size = sizeof(cm);
        log("enter QueryComputeMemoryInfo"); int rc = api.queryCompute(&cm);
        log("query_compute rc=0x%08x bytes=%llu",(unsigned)rc,(unsigned long long)cm.cpu_gpu_size);
        size_t bytes = 0;
        if (rc || !cm.cpu_gpu_size || !alignSize(cm.cpu_gpu_size,64u<<20,bytes)) return false;
        if (!direct(compute,bytes)) return false;
        cm.cpu_gpu_size = compute.size; cm.cpu_gpu = compute.address;
        return true;
    }
public:
    bool allowQueueRebuild=false;
    DecoderSession(const DecoderApi& functions, Log logger, uint64_t (*timer)()=nullptr): api(functions),log(logger),clockUs(timer) {}
    bool setProgressiveOptimization(bool enabled){if(decoder)return false;progressiveOptimization=enabled;return true;}
    bool setUnwrittenGuard(bool enabled){if(decoder)return false;unwrittenGuard=enabled;return true;}
    size_t alignedFrameBytes()const{return frameSize;}
    unsigned unwrittenOutputs()const{return untouchedOutputs;}
    bool setDpbFrames(int frames){if(decoder || (frames!=-1 && frames!=8))return false;dpbFrames=frames;return true;}
    bool setOutputPool(unsigned slots,bool noReuse=false){if(decoder || slots<8 || slots>256)return false;outputSlots=slots;noOutputReuse=noReuse;return true;}
    bool setCacheTransfers(bool enabled){if(decoder)return false;cacheTransfers=enabled;return true;}
    bool resetAtKeyframe(){if(!decoder)return false;int rc=api.reset(decoder);log("decoder_keyframe_reset rc=0x%08x supplied_frames=%u pool_cursor_preserved=1",(unsigned)rc,frameSlot);return rc==0;}
    uint64_t gateWaitUs()const{return videoGateWaitUs;}
    const DecodeMetrics& results() const { return metrics; }
    // Synchronous consumer must finish before the decoder can reuse the ring.
    void setConsumer(bool (*callback)(void*,const SceVideodec2OutputInfo&),void* context) {
        consumer=callback;consumerContext=context;
    }
    DecoderSession(const DecoderSession&) = delete;
    DecoderSession& operator=(const DecoderSession&) = delete;
    ~DecoderSession() { close(); }
    bool close() {
        if (decoder) {
            log("decoder_cache_transfers enabled=%d calls=%llu bytes=%llu elapsed_us=%llu",cacheTransfers,(unsigned long long)cacheTransferCalls,(unsigned long long)cacheTransferBytes,(unsigned long long)cacheTransferUs);
            log("decoder_output_ownership unaccepted_pictures=%u other_slot_pictures=%u trace_count=%u",unacceptedPictures,otherSlotPictures,ownershipCount);
            for(unsigned i=0;i<ownershipCount;++i)log("decoder_output_ownership_entry sequence=%u accepted=%u supplied_slot=%u returned_slot=%d",ownership[i].sequence,ownership[i].accepted,ownership[i].supplied,ownership[i].returned);
            int rc = api.deleteDecoder(decoder); log("delete_decoder rc=0x%08x",(unsigned)rc);
            if (rc) { log("cleanup_retained=1 reason=decoder_delete_failed"); return false; }
            decoder = nullptr;
        }
        if (queue) {
            int rc = api.releaseQueue(queue); log("release_queue rc=0x%08x",(unsigned)rc);
            if (rc) { log("cleanup_retained=1 reason=queue_release_failed"); return false; }
            queue = nullptr;
        }
        freeBlock(frames); freeBlock(input); freeBlock(shared); freeBlock(gpu);
        if (cpu) {
            log("release_flexible rc=0x%08x",(unsigned)api.releaseFlexible(cpu,cpuSize));
            log("unmap_flexible rc=0x%08x",(unsigned)api.unmap(cpu,cpuSize));
            cpu = nullptr; cpuSize = 0;
        }
        freeBlock(compute);
        return true;
    }
    bool open(unsigned width, unsigned height, bool avc,unsigned pipelineDepth=4,bool tenBit=false) {
        if(pipelineDepth!=1 && pipelineDepth!=4){log("decoder_pipeline_rejected depth=%u",pipelineDepth);return false;}
        if (!api.complete() || decoder || queue) {
            log("open_rejected complete=%d decoder=%d queue=%d",api.complete(),decoder!=nullptr,queue!=nullptr);
            log("api_present compute=%d allocq=%d freeq=%d query=%d create=%d delete=%d reset=%d decode=%d flush=%d limit=%d alloc=%d map=%d release=%d unmap=%d flex=%d freeflex=%d",
                api.queryCompute!=nullptr,api.allocateQueue!=nullptr,api.releaseQueue!=nullptr,api.queryDecoder!=nullptr,
                api.createDecoder!=nullptr,api.deleteDecoder!=nullptr,api.reset!=nullptr,api.decode!=nullptr,api.flush!=nullptr,
                api.directLimit!=nullptr,api.allocateDirect!=nullptr,api.mapDirect!=nullptr,api.releaseDirect!=nullptr,
                api.unmap!=nullptr,api.mapFlexible!=nullptr,api.releaseFlexible!=nullptr);
            return false;
        }
        SceVideodec2ComputeMemoryInfo cm{};
        if (!prepareCompute(cm)) return false;
        SceVideodec2ComputeConfigInfo cc{}; cc.size = sizeof(cc);
        log("enter AllocateComputeQueue"); int rc = api.allocateQueue(&cc,&cm,&queue);
        log("allocate_queue rc=0x%08x nonnull=%d",(unsigned)rc,queue!=nullptr);
#ifdef PSTUBE_REGISTERED_TITLE
        // The test console rejected this allocation once, then accepted the
        // next video. Retry only this result while no queue has been acquired.
        const unsigned retryDelays[] = {100000u, 250000u};
        for (unsigned delay : retryDelays) {
            if (static_cast<unsigned>(rc) != 0x811d0200u || queue) break;
            sceKernelUsleep(delay);
            rc = api.allocateQueue(&cc, &cm, &queue);
            log("decoder_queue_retry delay_us=%u rc=0x%08x acquired=%d", delay, (unsigned)rc, queue!=nullptr);
        }
        // A failed allocation owns no queue. Rebuild only its backing block,
        // before allocating any decoder, input or output memory.
        if (allowQueueRebuild && !queue && static_cast<unsigned>(rc)==0x811d0200u) {
            rc=api.unmap(compute.address,compute.size);
            log("decoder_queue_rebuild unmap_rc=0x%08x",(unsigned)rc);
            if (rc) return false;
            compute.address=nullptr;
            rc=api.releaseDirect(compute.offset,compute.size);
            log("decoder_queue_rebuild release_rc=0x%08x",(unsigned)rc);
            if (rc) return false;
            compute={};
            sceKernelUsleep(750000u);
            if (!prepareCompute(cm)) return false;
            cc={}; cc.size=sizeof(cc);
            rc=api.allocateQueue(&cc,&cm,&queue);
            log("decoder_queue_rebuild delay_us=750000 rc=0x%08x acquired=%d",(unsigned)rc,queue!=nullptr);
        }
#endif
        if (rc || !queue || !vp9Config(width,height,queue,config)) return false;
        if(tenBit && !avc)config.profile=2;
        config.optimize_progressive=progressiveOptimization?1:0;log("decoder_progressive_optimization enabled=%d",progressiveOptimization);
        config.max_dpb_frames=dpbFrames;log("decoder_dpb max_frames=%d",dpbFrames);
        config.pipeline_depth=pipelineDepth;log("decoder_pipeline depth=%u",pipelineDepth);
        if (avc) { config.codec_type = SCE_VIDEODEC2_CODEC_AVC; config.profile = 100; config.max_level = width > 1920 || height > 1088 ? 52 : 51; }
#ifdef PSTUBE_NATIVE_HTTPS
        // Query only: do not allocate/create a second decoder or present SDR as HDR.
        // Public EVO native backend uses VP9 profile 2 / shallow pipeline for 10-bit.
        static unsigned hdrQueried=0;unsigned hdrBit=height>1440?2:1;
        if(!avc && height>1080 && !(hdrQueried&hdrBit)){hdrQueried|=hdrBit;auto hdr=config;hdr.profile=2;hdr.pipeline_depth=1;SceVideodec2DecoderMemoryInfo requirement{};requirement.size=sizeof(requirement);
            int hdrRc=api.queryDecoder(&hdr,&requirement);log("native_hdr_profile2_query resolution=%ux%u rc=0x%08x frame_bytes=%llu",width,height,(unsigned)hdrRc,(unsigned long long)requirement.max_frame_size);}
#endif
        SceVideodec2DecoderMemoryInfo memory{}; memory.size = sizeof(memory);
        log("enter QueryDecoderMemoryInfo codec=%u profile=%u size=%dx%d level=%u",config.codec_type,config.profile,config.max_width,config.max_height,config.max_level);
        rc = api.queryDecoder(&config,&memory);
        log("query_decoder rc=0x%08x cpu=%llu gpu=%llu shared=%llu frame=%llu alignment=%u",(unsigned)rc,(unsigned long long)memory.cpu_size,(unsigned long long)memory.gpu_size,(unsigned long long)memory.cpu_gpu_size,(unsigned long long)memory.max_frame_size,memory.frame_alignment);
        size_t cpuBytes=0,gpuBytes=0,sharedBytes=0;
        if (rc || !alignSize(memory.cpu_size,256u<<20,cpuBytes) || !alignSize(memory.gpu_size,1024u<<20,gpuBytes) || !alignSize(memory.cpu_gpu_size,512u<<20,sharedBytes) || !alignSize(memory.max_frame_size,64u<<20,frameSize) || !frameSize) return false;
        if (memory.frame_alignment > 0x4000 || (memory.frame_alignment && (memory.frame_alignment & (memory.frame_alignment-1)))) return false;
        log("decoder_output_pool slots=%u no_reuse=%d bytes=%llu",outputSlots,noOutputReuse,(unsigned long long)(frameSize*outputSlots));
        if (gpuBytes + sharedBytes + frameSize*outputSlots + (32u<<20) + compute.size > (1536ull<<20)) return false;
        if (cpuBytes) {
            cpuSize = cpuBytes; log("enter MapNamedFlexibleMemory"); rc = api.mapFlexible(&cpu,cpuSize,3,0,"PStubeVdecProbe");
            log("map_flexible rc=0x%08x",(unsigned)rc); if (rc || !cpu) return false;
        }
        if (!direct(gpu,gpuBytes) || !direct(shared,sharedBytes) || !direct(input,32u<<20) || !direct(frames,frameSize*outputSlots)) return false;
        memory.cpu_size=cpuSize; memory.cpu=cpu; memory.gpu_size=gpu.size; memory.gpu=gpu.address; memory.cpu_gpu_size=shared.size; memory.cpu_gpu=shared.address;
        log("enter CreateDecoder"); rc = api.createDecoder(&config,&memory,&decoder);
        log("create_decoder rc=0x%08x nonnull=%d",(unsigned)rc,decoder!=nullptr);
        if (rc || !decoder) return false;
        log("enter Reset"); rc=api.reset(decoder); log("reset rc=0x%08x",(unsigned)rc);
        return rc == 0;
    }
    bool picture(const SceVideodec2OutputInfo& out) {
        log("picture valid=%u error=%u count=%u codec=%u width=%u height=%u pitch=%u pitch_bytes=%u format=%u bytes=%llu",out.valid,out.error,out.picture_count,out.codec,out.width,out.height,out.pitch,out.pitch_bytes,out.frame_format,(unsigned long long)out.buffer_size);
        if (!out.valid || out.error || !out.picture_count || out.codec != config.codec_type || !out.buffer || !out.width || !out.height || (out.height&1) || (out.width&1) || out.width > (unsigned)config.max_width || out.height > (unsigned)config.max_height || out.pitch < out.width || out.pitch > 8192 || (config.profile==2 ? out.pitch_bytes!=2*out.pitch : (out.pitch_bytes && out.pitch_bytes!=out.pitch))) return false;
        uint64_t need=uint64_t(out.pitch_bytes?out.pitch_bytes:out.pitch)*out.height*3/2;
        uintptr_t start=reinterpret_cast<uintptr_t>(frames.address), pointer=reinterpret_cast<uintptr_t>(out.buffer);
        if (pointer < start || pointer-start >= frames.size || need > frames.size-(pointer-start) || need > out.buffer_size) return false;
        if(!transfer(out.buffer,static_cast<size_t>(need)))return false;
        ++metrics.pictures;
        // The registered player discards probe hashes. Retain full diagnostics
        // for standalone fixtures and all per-picture bounds and cache checks.
#ifndef PSTUBE_REGISTERED_TITLE
        uint64_t hash=1469598103934665603ull;const auto* pixels=static_cast<const uint8_t*>(out.buffer);
        for(uint64_t i=0;i<uint64_t(out.pitch)*out.height;i+=97)hash=(hash^pixels[i])*1099511628211ull;
        log("hardware_picture_validated=1 luma_sample_hash=%016llx",(unsigned long long)hash);
#endif
        return !consumer || consumer(consumerContext,out);
    }
    bool submit(const uint8_t* data,size_t size,unsigned sequence,bool& gotPicture) {
        gotPicture=false;
        if (!decoder || !data || !size || size > (8u<<20)) return false;
        if(noOutputReuse && frameSlot>=outputSlots){log("decoder_output_pool_exhausted slots=%u",outputSlots);return false;}
        unsigned slot=frameSlot++;
        void* au=static_cast<uint8_t*>(input.address)+(slot%4)*(8u<<20); memcpy(au,data,size);
        SceVideodec2InputData in{}; in.size=sizeof(in); in.au=au; in.au_size=size; in.pts=sequence; in.dts=UINT64_MAX;
        SceVideodec2FrameBuffer fb{}; fb.size=sizeof(fb); fb.buffer=static_cast<uint8_t*>(frames.address)+(slot%outputSlots)*frameSize; fb.buffer_size=frameSize;
        SceVideodec2OutputInfo out{}; out.size=sizeof(out);
        if(unwrittenGuard)memset(fb.buffer,0xa5,frameSize);
        if(!transfer(au,size) || !transfer(fb.buffer,frameSize))return false;
        log("enter Decode sequence=%u bytes=%llu",sequence,(unsigned long long)size);
        uint64_t waiting=clockUs?clockUs():0;if(MediaSerializeVideoAudio)pthread_mutex_lock(&MediaVideoAudioMutex);
        uint64_t begin=clockUs?clockUs():0;if(MediaSerializeVideoAudio && begin>=waiting)videoGateWaitUs+=begin-waiting;
        int rc=api.decode(decoder,&in,&fb,&out);
        uint64_t end=clockUs?clockUs():0;if(MediaSerializeVideoAudio)pthread_mutex_unlock(&MediaVideoAudioMutex);
        if(clockUs && end>=begin) metrics.record(end-begin);
        log("decode rc=0x%08x accepted=%u valid=%u error=%u",(unsigned)rc,fb.accepted,out.valid,out.error);
        if (rc || out.error){uint64_t hash=1469598103934665603ull,stagedHash=1469598103934665603ull,prefix=0;for(size_t i=0;i<size;++i){hash^=data[i];hash*=1099511628211ull;stagedHash^=static_cast<const uint8_t*>(au)[i];stagedHash*=1099511628211ull;}memcpy(&prefix,data,size<8?size:8);
            log("native_decode_failure submitted_sequence=%u au_bytes=%llu au_fnv64=%016llx staged_fnv64=%016llx duration_us=%llu prefix_le=%016llx pipeline_depth=%u rc=0x%08x accepted=%u valid=%u error=%u pictures=%u width=%u height=%u pitch=%u output_bytes=%llu",sequence,(unsigned long long)size,(unsigned long long)hash,(unsigned long long)stagedHash,(unsigned long long)(end>=begin?end-begin:0),(unsigned long long)prefix,config.pipeline_depth,(unsigned)rc,fb.accepted,out.valid,out.error,out.picture_count,out.width,out.height,out.pitch,(unsigned long long)out.buffer_size);return false;}
        if(out.valid){bool other=out.buffer!=fb.buffer;if(!fb.accepted)++unacceptedPictures;if(other)++otherSlotPictures;
            if((!fb.accepted || other) && ownershipCount<32){uintptr_t base=reinterpret_cast<uintptr_t>(frames.address),ptr=reinterpret_cast<uintptr_t>(out.buffer);int returned=frameSize && ptr>=base && ptr-base<frames.size?static_cast<int>((ptr-base)/frameSize):-1;
                ownership[ownershipCount++]={sequence,fb.accepted,slot%outputSlots,returned};}}
        bool untouched=false;if(!checkUnwritten(fb,out,untouched))return false;
        if (out.valid && !untouched) { gotPicture=picture(out); if (!gotPicture) return false; }
        // accepted describes the supplied output slot, not input-AU consumption.
        // A successful call can delay output until a later AU or Flush.
        return true;
    }
    bool drain(bool& gotPicture) {
        gotPicture=false;
        if (!decoder) return false;
        for (unsigned i=0;i<16;++i) {
            if(noOutputReuse && frameSlot>=outputSlots)return false;
            SceVideodec2FrameBuffer fb{};fb.size=sizeof(fb);fb.buffer=static_cast<uint8_t*>(frames.address)+(frameSlot++%outputSlots)*frameSize;fb.buffer_size=frameSize;
            SceVideodec2OutputInfo out{};out.size=sizeof(out);
            if(unwrittenGuard)memset(fb.buffer,0xa5,frameSize);
            if(!transfer(fb.buffer,frameSize))return false;
            log("enter Flush attempt=%u",i);
            uint64_t waiting=clockUs?clockUs():0;if(MediaSerializeVideoAudio)pthread_mutex_lock(&MediaVideoAudioMutex);
            uint64_t begin=clockUs?clockUs():0;if(MediaSerializeVideoAudio && begin>=waiting)videoGateWaitUs+=begin-waiting;
            int rc=api.flush(decoder,&fb,&out);
            uint64_t end=clockUs?clockUs():0;if(MediaSerializeVideoAudio)pthread_mutex_unlock(&MediaVideoAudioMutex);
            if(clockUs && end>=begin) metrics.record(end-begin,true);
            log("flush rc=0x%08x",(unsigned)rc);
            if (rc || out.error) return false;
            if (!out.valid) return true;
            bool untouched=false;if(!checkUnwritten(fb,out,untouched))return false;if(untouched)continue;
            if (!picture(out)) return false;gotPicture=true;
        }
        return false;
    }
};
}
