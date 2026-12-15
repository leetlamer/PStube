#pragma once
#include "../../src/shared/app_storage.h"
#include "decoder_session.h"
#include <stdio.h>
#include <pthread.h>
#include <zlib.h>
namespace pstube_native {
inline uint32_t poolLe32(const uint8_t* p){return uint32_t(p[0])|uint32_t(p[1])<<8|uint32_t(p[2])<<16|uint32_t(p[3])<<24;}
inline uint64_t poolLe64(const uint8_t* p){return uint64_t(poolLe32(p))|uint64_t(poolLe32(p+4))<<32;}
inline uint64_t poolHash(const uint8_t* p,size_t n){uint64_t h=1469598103934665603ull;for(size_t i=0;i<n;++i)h=(h^p[i])*1099511628211ull;return h;}
struct PoolExpected {uint64_t pts=0,packetHash=0,gridHash=0;uint32_t bytes=0,yCrc=0,uvCrc=0;const uint8_t* data=nullptr;};
class PoolSource {
    DecoderApi& api;DirectBlock memory;
public:
    static constexpr unsigned Count=3600;unsigned count=0;unsigned width=0,height=0,coded=0;PoolExpected expected[Count]{};
    PoolSource(DecoderApi& a):api(a){}
    bool open(const char* sourcePath,const char* referencePath,Log log){
        FILE* reference=fopen(referencePath,"rb");if(!reference){log("pool_reference_missing=1");return false;}uint8_t header[32]{};bool ok=fread(header,1,32,reference)==32 && !memcmp(header,"PSTREF01",8);
        count=poolLe32(header+16);width=poolLe32(header+8);height=poolLe32(header+12);coded=poolLe32(header+20);
        ok=ok && width>=16 && width<=3840 && height>=16 && height<=2160 && !(width&1) && !(height&1) && count>=190 && count<=Count && coded>=count && coded<=count*8 && poolLe32(header+24)==1000000 && poolLe32(header+28)==1;
        for(unsigned i=0;ok && i<count;++i){uint8_t row[40]{};ok=fread(row,1,40,reference)==40;if(ok){auto& e=expected[i];e.pts=poolLe64(row);e.packetHash=poolLe64(row+8);e.gridHash=poolLe64(row+16);e.bytes=poolLe32(row+24);e.yCrc=poolLe32(row+28);e.uvCrc=poolLe32(row+32);ok=e.bytes && e.bytes<=8u*1024*1024 && (!i || e.pts>expected[i-1].pts);}}
        if(ok)ok=fgetc(reference)==EOF && !ferror(reference);if(fclose(reference))ok=false;if(!ok){log("pool_reference_invalid=1");return false;}
        memory.size=64u*1024*1024;int rc=api.allocateDirect(0,api.directLimit(),memory.size,0x4000,12,&memory.offset);if(rc){memory.offset=-1;return false;}rc=api.mapDirect(&memory.address,memory.size,0x33,0,memory.offset,0x4000);if(rc || !memory.address)return false;
        FILE* source=fopen(sourcePath,"rb");if(!source){log("pool_source_missing=1");return false;}memset(header,0,sizeof(header));ok=fread(header,1,32,source)==32 && !memcmp(header,"DKIF",4) && header[4]==0 && header[5]==0 && header[6]==32 && header[7]==0 && !memcmp(header+8,"VP90",4) && (unsigned(header[12])|(unsigned(header[13])<<8))==width && (unsigned(header[14])|(unsigned(header[15])<<8))==height && poolLe32(header+16)==1000000 && poolLe32(header+20)==1 && poolLe32(header+24)>=count;
        size_t used=0;unsigned actualCoded=0;
        for(unsigned i=0;ok && i<count;++i){uint8_t row[12]{};auto& e=expected[i];ok=fread(row,1,12,source)==12 && poolLe32(row)==e.bytes && poolLe64(row+4)==e.pts && e.bytes<=memory.size-used;if(!ok)break;
            auto* data=static_cast<uint8_t*>(memory.address)+used;ok=fread(data,1,e.bytes,source)==e.bytes && poolHash(data,e.bytes)==e.packetHash;if(!ok)break;e.data=data;used+=e.bytes;
            AccessUnit units[8]{};unsigned count=0;ok=splitVp9(data,e.bytes,units,count);actualCoded+=count;
        }
        if(fclose(source))ok=false;ok=ok && actualCoded==coded;log("pool_source_verified ok=%d packets=%u coded=%u bytes=%zu network=0",ok,count,actualCoded,used);return ok;
    }
    bool close(){bool ok=true;if(memory.address){ok=api.unmap(memory.address,memory.size)==0;memory.address=nullptr;}if(memory.offset>=0){ok=api.releaseDirect(memory.offset,memory.size)==0 && ok;memory.offset=-1;}return ok;}
    ~PoolSource(){close();}
};
struct PoolResult {bool complete=false,cleaned=false,skipped=false;unsigned gridMatches=0,yMatches=0,uvMatches=0,visible=0,coded=0;};
struct PoolPass {
    DecoderApi& api;PoolSource& source;Log log;uint64_t (*clockUs)();unsigned slots;bool noReuse;PoolResult result{};unsigned mismatchLogs=0;bool shown=false,pending=false;unsigned packet=0,startPacket=0,endPacket=190;bool resetTarget=false,resetAllKeys=false;unsigned resets=0;int dpbFrames=-1;bool progressiveOptimization=true,wholePackets=false;unsigned submissions=0;unsigned pipelineDepth=1;bool auditRaw=false;const char* auditPath=nullptr;FILE* auditFile=nullptr;unsigned auditOutputs=0,auditMatches=0;bool auditFlushing=false;
    bool auditRow(const char* kind,uint64_t hash=0,uint32_t yc=0,uint32_t uc=0,int exact=-1,unsigned pictures=0,unsigned pitch=0){return auditFile && fprintf(auditFile,"%s,%u,%u,%d,%d,%016llx,%08x,%08x,%d,%u,%u\n",kind,packet,result.coded?result.coded-1:0,shown,auditFlushing,(unsigned long long)hash,yc,uc,exact,pictures,pitch)>0;}
    bool unwrittenGuard=false,visibleQueueOnly=false;
    bool queuedOutputs=false;struct PendingOutput{unsigned packet;bool visible;};PendingOutput outputQueue[32]{};unsigned queueRead=0,queueWrite=0,hiddenOutputs=0,maxPending=0;
    bool enqueue(unsigned index,bool visible){if(queueWrite-queueRead>=32)return false;outputQueue[queueWrite++%32]={index,visible};unsigned depth=queueWrite-queueRead;if(depth>maxPending)maxPending=depth;return true;}static constexpr unsigned Target=182;
    static bool consume(void* context,const SceVideodec2OutputInfo& out){auto& s=*static_cast<PoolPass*>(context);unsigned outputPacket=s.packet;bool visible=s.shown;
        if(s.queuedOutputs){if(s.queueRead==s.queueWrite){s.log("pool_unassociated_output=1");return false;}auto entry=s.outputQueue[s.queueRead++%32];outputPacket=entry.packet;visible=entry.visible;if(s.queueRead<=12)s.log("pool_queued_output ordinal=%u packet=%u visible=%d backlog=%u",s.queueRead-1,outputPacket,visible,s.queueWrite-s.queueRead);if(!visible)++s.hiddenOutputs;}
        if(!visible && !s.auditRaw)return true;if((!s.auditRaw && ((!s.queuedOutputs && !s.pending) || s.result.visible!=outputPacket-s.startPacket)) || out.width!=s.source.width || out.height!=s.source.height || out.frame_format || !out.buffer)return false;
        uint8_t grid[64*36*3];const auto* y=static_cast<const uint8_t*>(out.buffer);const auto* uv=y+size_t(out.pitch)*out.height;
        for(unsigned row=0;row<36;++row)for(unsigned col=0;col<64;++col){unsigned sy=static_cast<unsigned>(uint64_t(row)*out.height/36),sx=static_cast<unsigned>(uint64_t(col)*out.width/64);unsigned n=row*64+col;grid[n]=y[size_t(sy)*out.pitch+sx];grid[64*36+n]=uv[size_t(sy/2)*out.pitch+(sx&~1u)];grid[2*64*36+n]=uv[size_t(sy/2)*out.pitch+(sx&~1u)+1];}
        uint64_t hash=poolHash(grid,sizeof(grid));uLong yc=crc32(0,Z_NULL,0),uc=crc32(0,Z_NULL,0);for(unsigned row=0;row<out.height;++row)yc=crc32(yc,y+size_t(row)*out.pitch,out.width);for(unsigned row=0;row<out.height/2;++row)uc=crc32(uc,uv+size_t(row)*out.pitch,out.width);
        if(s.auditRaw){int exact=-1;for(unsigned i=0;i<s.source.count;++i)if(s.source.expected[i].gridHash==hash && s.source.expected[i].yCrc==yc && s.source.expected[i].uvCrc==uc){exact=static_cast<int>(i);break;}++s.auditOutputs;if(exact>=0)++s.auditMatches;return s.auditOutputs<=s.source.coded+16 && s.auditRow("output",hash,yc,uc,exact,out.picture_count,out.pitch);}
        const auto& e=s.source.expected[outputPacket];bool gm=hash==e.gridHash,ym=yc==e.yCrc,um=uc==e.uvCrc;s.result.gridMatches+=gm;s.result.yMatches+=ym;s.result.uvMatches+=um;
        if((!gm || !ym || !um) && s.mismatchLogs++<16){int other=-1;for(unsigned i=0;i<s.source.count;++i)if(s.source.expected[i].gridHash==hash){other=static_cast<int>(i);break;}s.log("pool_picture_mismatch slots=%u no_reuse=%d index=%u pts_us=%llu grid_match=%d y_crc_match=%d uv_crc_match=%d matches_other_index=%d",s.slots,s.noReuse,outputPacket,(unsigned long long)e.pts,gm,ym,um,other);}
        ++s.result.visible;s.pending=false;return true;
    }
    static void* entry(void* context){static_cast<PoolPass*>(context)->work();return nullptr;}
    void work(){if(auditRaw){auditFile=auditPath?fopen(auditPath,"w"):nullptr;if(!auditFile){result.cleaned=true;log("pool_raw_audit_open_failed=1");return;}if(fprintf(auditFile,"event,input_packet,coded_sequence,input_visible,flushing,grid_hash,y_crc,uv_crc,exact_reference_index,picture_count,pitch\n")<0){fclose(auditFile);auditFile=nullptr;result.cleaned=true;return;}}DecoderSession decoder(api,log,clockUs);bool ok=decoder.setUnwrittenGuard(unwrittenGuard) && decoder.setCacheTransfers(unwrittenGuard) && decoder.setProgressiveOptimization(progressiveOptimization) && decoder.setDpbFrames(dpbFrames) && decoder.setOutputPool(slots,noReuse) && decoder.open(source.width,source.height,false,pipelineDepth);if(!ok){result.skipped=noReuse || dpbFrames!=-1 || !progressiveOptimization || pipelineDepth!=1;result.cleaned=decoder.close();log("pool_open_failed slots=%u optional=%d cleaned=%d",slots,result.skipped,result.cleaned);if(auditFile){fclose(auditFile);auditFile=nullptr;}return;}
        decoder.setConsumer(consume,this);unsigned expectedCoded=0;
        for(packet=startPacket;ok && packet<endPacket;++packet){const auto& e=source.expected[packet];AccessUnit units[8]{};unsigned count=0,visible=0;bool visibility[8]{};ok=splitVp9(e.data,e.bytes,units,count);expectedCoded+=count;
            if(ok && ((packet==Target && resetTarget) || resetAllKeys)){bool key=count==1 && units[0].size>=4 && units[0].bytes[0]==0x82 && units[0].bytes[1]==0x49 && units[0].bytes[2]==0x83 && units[0].bytes[3]==0x42;if(resetAllKeys && !key){}else{ok=key && decoder.resetAtKeyframe();++resets;log("pool_target_reset packet=%u verified_profile0_key=%d ok=%d",packet,key,ok);}}
            for(unsigned i=0;ok && i<count;++i){ok=units[i].size && (units[i].bytes[0]&0xf0)==0x80;visibility[i]=bool(units[i].bytes[0]&10);visible+=visibility[i];}ok=ok && visible==1;
            if(ok && wholePackets){shown=true;pending=true;bool got=false;unsigned sequence=result.coded;result.coded+=count;++submissions;ok=decoder.submit(e.data,e.bytes,sequence,got);if(ok && pending){log("pool_delayed_packet_output packet=%u",packet);ok=false;}}
            else for(unsigned i=0;ok && i<count;++i){shown=visibility[i];pending=shown;bool got=false;if(queuedOutputs && (!visibleQueueOnly || shown) && !enqueue(packet,shown)){ok=false;log("pool_output_queue_overflow packet=%u",packet);break;}++submissions;ok=decoder.submit(units[i].bytes,units[i].size,result.coded++,got);if(ok && auditRaw)ok=auditRow(got?"submit_output":"submit_no_output");if(ok && !auditRaw && !queuedOutputs && shown && pending){log("pool_delayed_visible_output slots=%u packet=%u",slots,packet);ok=false;}}

        }
        if(ok && auditRaw){auditFlushing=true;bool got=false;ok=decoder.drain(got);if(auditFile && fclose(auditFile))ok=false;auditFile=nullptr;log("pool_raw_audit_result path=%s ok=%d outputs=%u exact_reference_outputs=%u coded=%u mapping_not_assumed=1",auditPath,ok,auditOutputs,auditMatches,result.coded);}
        if(auditFile){if(fclose(auditFile))ok=false;auditFile=nullptr;}
        if(ok && queuedOutputs){bool got=false;ok=decoder.drain(got);log("pool_output_drain ok=%d remaining=%u hidden_outputs=%u max_pending=%u",ok,queueWrite-queueRead,hiddenOutputs,maxPending);ok=ok && queueRead==queueWrite;}
        result.complete=ok && (auditRaw || result.visible==endPacket-startPacket) && result.coded==expectedCoded;log("pool_unwritten_summary enabled=%d suppressed=%u visible_queue_only=%d",unwrittenGuard,decoder.unwrittenOutputs(),visibleQueueOnly);result.cleaned=decoder.close();
        log("local_state_result start=%u end=%u reset_target=%d completed=%d visible=%u grid_exact=%u y_crc_exact=%u uv_crc_exact=%u resets=%u all_keys=%d dpb=%d progressive=%d whole_packets=%d submissions=%u pipeline=%u queued=%d hidden_outputs=%u max_pending=%u",startPacket,endPacket,resetTarget,result.complete,result.visible,result.gridMatches,result.yMatches,result.uvMatches,resets,resetAllKeys,dpbFrames,progressiveOptimization,wholePackets,submissions,pipelineDepth,queuedOutputs,hiddenOutputs,maxPending);
        log("local_pool_result slots=%u no_reuse=%d completed=%d cleaned=%d visible=%u coded=%u grid_exact=%u y_crc_exact=%u uv_crc_exact=%u network=0 audio=0 rendering=0",slots,noReuse,result.complete,result.cleaned,result.visible,result.coded,result.gridMatches,result.yMatches,result.uvMatches);
    }
};
inline bool runLocalPoolProbe(DecoderApi& api,Log log,uint64_t (*clockUs)(),const char* sourcePath=PSTUBE_LOGS "/pstube-react-native-v093-source.ivf",const char* referencePath=PSTUBE_LOGS "/pstube-react-pool-reference-v096.bin"){
    PoolSource source(api);if(!source.open(sourcePath,referencePath,log))return false;unsigned complete=0,correct=0,failed=0;bool ok=true;
    for(unsigned mode=0;mode<3;++mode){PoolPass pass{api,source,log,clockUs,8,false};pass.endPacket=source.count;pass.resetAllKeys=mode==0;pass.pipelineDepth=mode==2?4:1;pass.queuedOutputs=mode!=0;pass.visibleQueueOnly=mode!=0;pass.unwrittenGuard=mode!=0;
        log("local_state_begin mode=%u name=%s start=%u end=%u reset_all_keys=%d dpb=%d progressive=%d whole_packets=%d pipeline=%u queued=%d",mode,mode==0?"immediate_one_reset_control":mode==1?"sentinel_visible_queue_one":"sentinel_visible_queue_four",pass.startPacket,pass.endPacket,pass.resetAllKeys,pass.dpbFrames,pass.progressiveOptimization,pass.wholePackets,pass.pipelineDepth,pass.queuedOutputs);
        pthread_attr_t attr;int rc=pthread_attr_init(&attr);if(rc){ok=false;break;}rc=pthread_attr_setstacksize(&attr,2u*1024*1024);pthread_t worker{};if(!rc)rc=pthread_create(&worker,&attr,PoolPass::entry,&pass);pthread_attr_destroy(&attr);if(rc){log("pool_worker_failed mode=%u rc=%d",mode,rc);ok=false;break;}if(pthread_join(worker,nullptr)){ok=false;break;}
        if(pass.result.skipped && pass.result.cleaned){log("local_state_unsupported mode=%u dpb=%d",mode,pass.dpbFrames);continue;}
        if(!pass.result.cleaned){ok=false;break;}if(!pass.result.complete){++failed;log("local_packet_case_failed mode=%u cleaned=1",mode);if(mode==0){ok=false;break;}continue;}++complete;unsigned expected=pass.endPacket-pass.startPacket;correct+=pass.result.gridMatches==expected && pass.result.yMatches==expected && pass.result.uvMatches==expected;
    }
    bool closed=source.close();log("local_state_matrix operational_ok=%d completed_passes=%u exact_passes=%u failed_passes=%u expected_passes=3 correctness_not_implied=1",ok && closed,complete,correct,failed);return ok && closed;
}
}
