#pragma once
#include "native_worker_attributes.h"
#include "picture_audit.h"
#include "visible_timestamps.h"
#include "playback_window.h"
#include "nv12_layout.h"
#include "frame_guard.h"
namespace pstube_native {
// Captured 4K streams reproduced corruption at depth4; depth1 matched all sampled pictures.
inline unsigned nativePipelineForHeight(unsigned height){return height>1440?1u:4u;}
inline unsigned nativePipelineForPlayback(unsigned height,bool seekRestart){return seekRestart?1u:nativePipelineForHeight(height);}
// Own copied NV12 pictures until presentation completes; never lend decoder slots.
class DecodeAhead {
    static constexpr unsigned Slots=8;size_t packedStride=0;bool preferFive=false;
    size_t slotBytes() const{return packedStride?packedStride:(hdr10?32u:16u)*1024*1024;}
    DecoderApi& api;VideoPacketStream& input;Log log;uint64_t (*clockUs)();unsigned width,height,target;
    unsigned capacity=4,prebufferPictures=3;bool guardedOutput=false;VisibleTimestamps visibleTimestamps;unsigned existingInputs=0;unsigned visibleSubmitted=0,prerollSubmitted=0;int64_t discardBefore=-1;int64_t lastInputTimestamp=-1;
    unsigned nativePipeline=4;bool progressiveOptimization=true;bool cacheTransfers=false;unsigned completionWaitUs=0;uint64_t outputChanged=0,totalCompletionWaitUs=0;int64_t changedPts[32]{};unsigned changedCount=0;
    PlaybackWindow window;
    PictureAudit* audit=nullptr;DirectBlock memory;pthread_mutex_t mutex=PTHREAD_MUTEX_INITIALIZER;pthread_cond_t changed=PTHREAD_COND_INITIALIZER;pthread_t thread{};
    bool initializationComplete=false,initializationOk=false;bool timestampOverflow=false;bool decoderClosed=false,cancellationObserved=false,inputUnavailable=false;bool running=false,stopped=false,ended=false,failed=false,workerOk=false,shown=false,pending=false;unsigned head=0,count=0,highwater=0;int64_t pts=-1,lastPts=-1;
    struct Entry{SceVideodec2OutputInfo picture{};int64_t pts=-1;} entries[Slots]{};
    static uint64_t signature(const SceVideodec2OutputInfo& out){
        const auto* y=static_cast<const uint8_t*>(out.buffer);const auto* uv=y+size_t(out.pitch)*out.height;uint64_t hash=1469598103934665603ull;
        for(unsigned row=0;row<36;++row)for(unsigned col=0;col<64;++col){unsigned sy=static_cast<unsigned>(uint64_t(row)*out.height/36),sx=static_cast<unsigned>(uint64_t(col)*out.width/64);size_t c=size_t(sy/2)*out.pitch+(sx&~1u);
            hash=(hash^y[size_t(sy)*out.pitch+sx])*1099511628211ull;hash=(hash^uv[c])*1099511628211ull;hash=(hash^uv[c+1])*1099511628211ull;}
        return hash;
    }
    static void* entry(void* context){static_cast<DecodeAhead*>(context)->work();return nullptr;}
    static bool consume(void* context,const SceVideodec2OutputInfo& out){auto& self=*static_cast<DecodeAhead*>(context);if(self.guardedOutput){if(!self.visibleTimestamps.pop(self.pts)){self.log("decode_ahead_unassociated_written_output=1");return false;}self.pending=true;}else if(!self.shown){++self.hiddenOutputs;return true;}
        if(!self.pending || self.pts<0 || (self.lastPts>=0 && self.pts<=self.lastPts))return false;
        if(self.discardBefore>=0 && self.pts<self.discardBefore){++self.prerollOutputs;self.lastPts=self.pts;self.pending=false;return true;}
        size_t SlotBytes=self.slotBytes();uint64_t bytes=uint64_t(out.pitch_bytes?out.pitch_bytes:out.pitch)*out.height*3/2;if(!out.buffer || (!self.hdr10 && out.frame_format) || !bytes || bytes>SlotBytes || bytes>out.buffer_size){self.log("decode_ahead_picture_rejected bytes=%llu cap=%zu",(unsigned long long)bytes,SlotBytes);return false;}
        if(self.completionWaitUs){uint64_t before=signature(out),begin=self.clockUs();if(sceKernelUsleep(self.completionWaitUs)!=0)return false;self.totalCompletionWaitUs+=self.clockUs()-begin;
            if(signature(out)!=before){++self.outputChanged;if(self.changedCount<32)self.changedPts[self.changedCount++]=self.pts;}}
        pthread_mutex_lock(&self.mutex);while(self.count==self.capacity && !self.stopped)pthread_cond_wait(&self.changed,&self.mutex);
        if(self.stopped){self.cancellationObserved=true;pthread_mutex_unlock(&self.mutex);return false;}
        // One producer writes only the unpublished tail. Popping the head
        // does not change this slot. Shutdown joins this worker before unmap.
        const unsigned slot=(self.head+self.count)%self.capacity;
        pthread_mutex_unlock(&self.mutex);
        auto& entry=self.entries[slot];
        entry.picture=out;entry.picture.buffer=static_cast<uint8_t*>(self.memory.address)+slot*SlotBytes;
        entry.picture.buffer_size=bytes;entry.pts=self.pts;
        uint64_t copyBegin=self.clockUs();unsigned repaired=0;
        if(self.hdr10)memcpy(entry.picture.buffer,out.buffer,size_t(bytes));
        else if(!packNativeNv12(static_cast<const uint8_t*>(out.buffer),out.buffer_size,out.width,out.height,out.pitch,
                                static_cast<uint8_t*>(entry.picture.buffer),SlotBytes,&repaired)){
            self.log("decode_ahead_layout_rejected width=%u height=%u pitch=%u bytes=%llu",out.width,out.height,out.pitch,(unsigned long long)out.buffer_size);
            return false;
        }
        if((out.height&7) && (self.queued<3 || (repaired && self.queued%120==0)))self.log("native_nv12_padding visible_height=%u pitch=%u repaired_edge_rows=%u",out.height,out.pitch,repaired);
        uint64_t copied=self.clockUs()-copyBegin;
        if(self.audit && !self.audit->picture(entry.picture,self.pts))return false;
        pthread_mutex_lock(&self.mutex);
        if(self.stopped){self.cancellationObserved=true;pthread_mutex_unlock(&self.mutex);return false;}
        self.copyUs+=copied;if(copied>self.maxCopyUs)self.maxCopyUs=copied;++self.count;if(self.count>self.highwater)self.highwater=self.count;++self.queued;
        self.lastPts=self.pts;self.pending=false;pthread_cond_broadcast(&self.changed);pthread_mutex_unlock(&self.mutex);return true;}
    void work(){bool inputEof=false;DecoderSession decoder(api,log,clockUs);decoder.allowQueueRebuild=allowQueueRebuild;bool ok=decoder.setProgressiveOptimization(progressiveOptimization) && decoder.setUnwrittenGuard(guardedOutput) && decoder.setCacheTransfers(cacheTransfers || guardedOutput) && decoder.open(width,height,false,guardedOutput?nativePipeline:1,hdr10);decoder.setConsumer(consume,this);
        pthread_mutex_lock(&mutex);
        if(ok && preferFive && capacity==4 && !hdr10 && fitsFifthPicture(memory.size,decoder.alignedFrameBytes())){
            packedStride=decoder.alignedFrameBytes();
            capacity=5;
        }
        initializationOk=ok;initializationComplete=true;pthread_cond_broadcast(&changed);pthread_mutex_unlock(&mutex);log("decode_ahead_initialized ok=%d before_producer=1",ok);
        while(ok && (guardedOutput?visibleSubmitted<target+prerollSubmitted:queued<target) && coded<target*8+(discardBefore>=0?1800u:0u)){const uint8_t* bytes=nullptr;size_t size=0;int64_t timestamp=-1;if(!input.front(bytes,size,timestamp)){pthread_mutex_lock(&mutex);if(stopped)cancellationObserved=true;pthread_mutex_unlock(&mutex);inputEof=input.cleanEnd();inputUnavailable=!inputEof;ok=inputEof;break;}
            if(audit && !audit->packet(bytes,size,timestamp)){ok=false;input.pop();break;}
            AccessUnit units[8]{};unsigned n=0,visible=0;bool visibility[8]{};ok=splitVp9(bytes,size,units,n);if(n>1)++superframes;
            for(unsigned i=0;ok && i<n;++i){ok=vp9Shown(units[i],visibility[i]);if(visibility[i])++visible;}
            if(visible>1 || (visible && timestamp<0))ok=false;
            if(ok && visible && window.boundary(timestamp,discardBefore)){
                input.pop();
                break;
            }
            if(visible && lastInputTimestamp>=0 && timestamp-lastInputTimestamp>100000){log("decode_ahead_input_gap previous_us=%lld current_us=%lld delta_us=%lld packet=%u",(long long)lastInputTimestamp,(long long)timestamp,(long long)(timestamp-lastInputTimestamp),packets);/* A forward source timestamp gap is not a packet-integrity failure. */}if(visible)lastInputTimestamp=timestamp;
            for(unsigned i=0;ok && i<n && (guardedOutput?visibleSubmitted<target+prerollSubmitted:queued<target);++i){shown=visibility[i];pending=shown;pts=timestamp;if(!shown)++hiddenInputs;if(guardedOutput && shown){if(units[i].bytes[0]&8)++existingInputs;if(!visibleTimestamps.push(timestamp)){timestampOverflow=true;ok=false;log("decode_ahead_timestamp_queue_rejected=1 submitted=%u queued=%llu existing_inputs=%u current_pts_us=%lld",visibleSubmitted,(unsigned long long)queued,existingInputs,(long long)timestamp);break;}++visibleSubmitted;if(discardBefore>=0 && timestamp<discardBefore)++prerollSubmitted;}bool got=false;ok=decoder.submit(units[i].bytes,units[i].size,coded++,got);
                if(ok && !guardedOutput && shown && pending){log("decode_ahead_delayed_visible_output=1");ok=false;}}
            input.pop();++packets;
        }
        if(ok && guardedOutput){bool got=false;ok=decoder.drain(got) && visibleTimestamps.size()==0;}
        log("decode_ahead_written_output enabled=%d submitted_visible=%u queued=%llu pending_timestamps=%u timestamp_highwater=%u suppressed=%u pipeline=%u",guardedOutput,visibleSubmitted,(unsigned long long)queued,visibleTimestamps.size(),visibleTimestamps.highwater,decoder.unwrittenOutputs(),guardedOutput?nativePipeline:1);
        log("decode_ahead_preroll target_us=%lld submitted=%u discarded=%llu",(long long)discardBefore,prerollSubmitted,(unsigned long long)prerollOutputs);
        metrics=decoder.results();gateWait=decoder.gateWaitUs();bool closed=decoder.close();decoderClosed=closed;ok=ok && closed && (queued==target || ((inputEof || window.nextPts()>=0) && queued>0));
        pthread_mutex_lock(&mutex);workerOk=ok;if(!stopped && !ok)failed=true;ended=true;pthread_cond_broadcast(&changed);pthread_mutex_unlock(&mutex);
    }
public:
    bool hdr10=false,allowQueueRebuild=false;
    unsigned coded=0,packets=0,superframes=0,hiddenInputs=0,hiddenOutputs=0;uint64_t prerollOutputs=0,queued=0,gateWait=0,copyUs=0,maxCopyUs=0,frontWaits=0,frontWaitUs=0,maxFrontWaitUs=0;DecodeMetrics metrics;
    DecodeAhead(DecoderApi& a,VideoPacketStream& stream,Log l,uint64_t (*timer)(),unsigned w,unsigned h,unsigned pictures):api(a),input(stream),log(l),clockUs(timer),width(w),height(h),target(pictures){}
    void limitByTime(unsigned seconds){
        window.configure(seconds);
        // Safety bound only. A fractional or variable rate need not deliver
        // seconds * nominal_fps pictures before the first excluded packet.
        target=seconds*60u+1;
    }
    // Read only after finish() has joined the decoder thread.
    int64_t nextWindowPts()const{return window.nextPts();}
    bool closedForAudioRestart()const{return !running && decoderClosed && !failed;}
    bool closedForVideoRefresh()const{return !running && decoderClosed && (!failed || inputUnavailable);}
    bool canRetryLowerResolution()const{return decoderClosed && timestampOverflow;}
    bool setNativePipeline(unsigned depth){if(running || (depth!=1 && depth!=4))return false;nativePipeline=depth;return true;}
    bool setProgressiveOptimization(bool enabled){if(running)return false;progressiveOptimization=enabled;return true;}
    bool setDiscardBefore(int64_t timestamp){if(running || timestamp<0)return false;discardBefore=timestamp;return true;}
    bool configureBuffer(unsigned pictures,unsigned ready,bool extra=false){if(running || memory.address || pictures<4 || pictures>Slots || ready<3 || ready>pictures || ready>target)return false;preferFive=extra;capacity=pictures;prebufferPictures=ready;return true;}
    bool setGuardedOutput(bool enabled){if(running)return false;guardedOutput=enabled;return true;}
    bool setCacheTransfers(bool enabled){if(running)return false;cacheTransfers=enabled;return true;}
    bool setCompletionWait(unsigned microseconds){if(running || microseconds>5000)return false;completionWaitUs=microseconds;return true;}
    void setAudit(PictureAudit* value){audit=value;}
    bool open(){memory.size=capacity*slotBytes();int rc=api.allocateDirect(0,api.directLimit(),memory.size,0x4000,12,&memory.offset);if(rc){memory.offset=-1;log("decode_ahead_allocate rc=0x%08x",static_cast<unsigned>(rc));return false;}
        rc=api.mapDirect(&memory.address,memory.size,0x33,0,memory.offset,0x4000);log("decode_ahead_buffer slots=%u bytes=%zu map_rc=0x%08x",capacity,memory.size,static_cast<unsigned>(rc));return !rc && memory.address;}
    bool start(){log("decode_output_completion_wait requested_us=%u diagnostic=1",completionWaitUs);const auto* attr=nativeWorkerAttributes.get();int rc=attr?pthread_create(&thread,attr,entry,this):ENOMEM;running=!rc;log("decode_ahead_start rc=%d",rc);return running;}
    bool waitInitialized(){uint64_t until=clockUs()+20000000;while(clockUs()<until){pthread_mutex_lock(&mutex);bool done=initializationComplete,ok=initializationOk;pthread_mutex_unlock(&mutex);if(done)return ok;sceKernelUsleep(500);}log("decode_ahead_initialize_timeout=1");return false;}
    bool prebuffer(){uint64_t until=clockUs()+20000000;while(clockUs()<until){pthread_mutex_lock(&mutex);bool ready=count>=prebufferPictures,bad=failed || stopped || (ended && count<prebufferPictures);unsigned n=count;pthread_mutex_unlock(&mutex);
        if(bad)return false;if(ready){log("decode_ahead_prebuffer pictures=%u",n);return true;}sceKernelUsleep(500);}log("decode_ahead_prebuffer_timeout=1");return false;}
    int readiness(unsigned minimum){pthread_mutex_lock(&mutex);int state=failed || stopped || (ended && !count)?-1:count>=minimum || (ended && count)?1:0;pthread_mutex_unlock(&mutex);return state;}
    bool atEnd(){pthread_mutex_lock(&mutex);bool ok=ended && workerOk && !failed && !stopped && !count;pthread_mutex_unlock(&mutex);return ok;}
    unsigned refillTarget()const{return prebufferPictures;}
    bool front(SceVideodec2OutputInfo& picture,int64_t& timestamp){pthread_mutex_lock(&mutex);uint64_t begin=clockUs();bool waited=!count;while(!count && !ended && !stopped)pthread_cond_wait(&changed,&mutex);if(waited){++frontWaits;uint64_t elapsed=clockUs()-begin;frontWaitUs+=elapsed;if(elapsed>maxFrontWaitUs)maxFrontWaitUs=elapsed;}bool ok=count && !failed && !stopped;
        if(ok){picture=entries[head].picture;timestamp=entries[head].pts;}pthread_mutex_unlock(&mutex);return ok;}
    int64_t nextTimestamp(){
        pthread_mutex_lock(&mutex);
        int64_t pts=count>1 && !failed && !stopped?entries[(head+1)%capacity].pts:-1;
        pthread_mutex_unlock(&mutex);
        return pts;
    }
    void pop(){pthread_mutex_lock(&mutex);if(count){head=(head+1)%capacity;--count;}pthread_cond_broadcast(&changed);pthread_mutex_unlock(&mutex);}
    bool finish(bool drain){if(!drain){pthread_mutex_lock(&mutex);stopped=true;pthread_cond_broadcast(&changed);pthread_mutex_unlock(&mutex);input.finish();}
        if(running){pthread_join(thread,nullptr);running=false;}log("decode_output_observation wait_us=%u total_wait_us=%llu changed_outputs=%llu",completionWaitUs,(unsigned long long)totalCompletionWaitUs,(unsigned long long)outputChanged);for(unsigned i=0;i<changedCount;++i)log("decode_output_changed pts_us=%lld",(long long)changedPts[i]);log("decode_ahead_result ok=%d queued=%llu highwater=%u capacity=%u copy_us=%llu max_copy_us=%llu front_waits=%llu front_wait_us=%llu max_front_wait_us=%llu",workerOk,(unsigned long long)queued,highwater,capacity,(unsigned long long)copyUs,(unsigned long long)maxCopyUs,(unsigned long long)frontWaits,(unsigned long long)frontWaitUs,(unsigned long long)maxFrontWaitUs);return workerOk;}
    bool finishCancelled(){finish(false);bool ok=decoderClosed && !failed && (cancellationObserved || workerOk);log("decode_ahead_cancel_result ok=%d observed=%d decoder_closed=%d prior_failure=%d",ok,cancellationObserved,decoderClosed,failed);return ok;}
    bool close(){bool ok=true;if(memory.address){int rc=api.unmap(memory.address,memory.size);log("decode_ahead_unmap rc=0x%08x",static_cast<unsigned>(rc));ok=!rc;memory.address=nullptr;}if(memory.offset>=0){int rc=api.releaseDirect(memory.offset,memory.size);log("decode_ahead_release rc=0x%08x",static_cast<unsigned>(rc));ok=ok && !rc;memory.offset=-1;}return ok;}
    ~DecodeAhead(){if(running)finish(false);close();pthread_cond_destroy(&changed);pthread_mutex_destroy(&mutex);}
};
}
