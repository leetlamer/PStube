#pragma once
#include "../../src/shared/app_storage.h"
#include "decoder_session.h"
#include <stdio.h>
namespace pstube_native {
// Worker-owned capture. No file writes during playback; bounded direct memory.
class PictureAudit {
    DecoderApi& api;Log log;DirectBlock memory;size_t encodedBytes=32,sampleBytes=32;unsigned packets=0,pictures=0,width=0,height=0,limit=180;bool failed=false,bestEffort=false,truncated=false;
    size_t encodedCap=64u*1024*1024;
    static void le(uint8_t* p,uint64_t value,unsigned n){for(unsigned i=0;i<n;++i)p[i]=static_cast<uint8_t>(value>>(8*i));}
    bool writeFile(const char* path,const uint8_t* bytes,size_t size){FILE* f=appStorage::writeFile(path);if(!f)return false;bool ok=fwrite(bytes,1,size,f)==size;if(fclose(f))ok=false;return ok;}
public:
    static constexpr unsigned Limit=3600,GridWidth=64,GridHeight=36;
    PictureAudit(DecoderApi& a,Log l):api(a),log(l){}
    void setBestEffort(){bestEffort=true;}
    bool open(unsigned w,unsigned h,unsigned requested=180,unsigned encodedMiB=64){if(encodedMiB!=64 && encodedMiB!=128 && encodedMiB!=256)return false;encodedCap=size_t(encodedMiB)*1024*1024;if(!w || !h || (w&1) || (h&1) || w>65535 || h>65535 || !requested || requested>Limit)return false;width=w;height=h;limit=requested;memory.size=encodedCap+32u*1024*1024;
        int rc=api.allocateDirect(0,api.directLimit(),memory.size,0x4000,12,&memory.offset);if(rc){memory.offset=-1;return false;}
        rc=api.mapDirect(&memory.address,memory.size,0x33,0,memory.offset,0x4000);if(rc || !memory.address)return false;
        auto* b=static_cast<uint8_t*>(memory.address);memset(b,0,32);memcpy(b,"DKIF",4);le(b+6,32,2);memcpy(b+8,"VP90",4);le(b+12,w,2);le(b+14,h,2);le(b+16,1000000,4);le(b+20,1,4);
        b+=encodedCap;memset(b,0,32);memcpy(b,"PSTAUD02",8);le(b+8,w,4);le(b+12,h,4);le(b+16,GridWidth,4);le(b+20,GridHeight,4);return true;
    }
    bool packet(const uint8_t* data,size_t size,int64_t pts){if(pictures>=limit || truncated)return true;if(!memory.address || !data || !size || size>UINT32_MAX || encodedBytes>encodedCap-12 || size>encodedCap-encodedBytes-12){if(bestEffort && memory.address){truncated=true;log("picture_audit_truncated encoded_bytes=%zu packets=%u pictures=%u",encodedBytes,packets,pictures);return true;}failed=true;return false;}
        auto* b=static_cast<uint8_t*>(memory.address)+encodedBytes;le(b,size,4);le(b+4,pts>=0?static_cast<uint64_t>(pts):0,8);memcpy(b+12,data,size);encodedBytes+=12+size;++packets;return true;}
    bool picture(const SceVideodec2OutputInfo& out,int64_t pts){if(pictures>=limit || truncated)return true;if(!memory.address || !out.buffer || pts<0 || out.width!=width || out.height!=height || out.pitch<width || out.frame_format || uint64_t(out.pitch)*height*3/2>out.buffer_size || sampleBytes+8+3*GridWidth*GridHeight>memory.size-encodedCap){failed=true;return false;}
        auto* b=static_cast<uint8_t*>(memory.address)+encodedCap+sampleBytes;le(b,static_cast<uint64_t>(pts),8);b+=8;auto* y=static_cast<const uint8_t*>(out.buffer);
        const uint8_t* uv=y+size_t(out.pitch)*height;
        for(unsigned row=0;row<GridHeight;++row)for(unsigned col=0;col<GridWidth;++col){unsigned sy=static_cast<unsigned>(size_t(row)*height/GridHeight),sx=static_cast<unsigned>(size_t(col)*width/GridWidth);size_t i=row*GridWidth+col;
            b[i]=y[size_t(sy)*out.pitch+sx];b[GridWidth*GridHeight+i]=uv[size_t(sy/2)*out.pitch+(sx&~1u)];b[2*GridWidth*GridHeight+i]=uv[size_t(sy/2)*out.pitch+(sx&~1u)+1];}
        sampleBytes+=8+3*GridWidth*GridHeight;++pictures;return true;}
    bool save(const char* ivf,const char* samples,bool partial=false){if(!memory.address || failed || (!partial && pictures!=limit) || !packets){log("picture_audit_incomplete frames=%u packets=%u failed=%d",pictures,packets,failed);return false;}
        auto* b=static_cast<uint8_t*>(memory.address);le(b+24,packets,4);le(b+encodedCap+24,pictures,4);
        bool ok=writeFile(ivf,b,encodedBytes);ok=writeFile(samples,b+encodedCap,sampleBytes) && ok;
        log("picture_audit_saved partial=%d truncated=%d ok=%d frames=%u packets=%u encoded_bytes=%zu sample_bytes=%zu planes=YUV copied_output=1 file_io_during_playback=0",partial,truncated,ok,pictures,packets,encodedBytes,sampleBytes);return ok;}
    bool saveSamples(const char* samples){if(!memory.address || failed)return false;auto* b=static_cast<uint8_t*>(memory.address)+encodedCap;le(b+24,pictures,4);bool ok=writeFile(samples,b,sampleBytes);log("picture_audit_samples_saved ok=%d pictures=%u packets=%u",ok,pictures,packets);return ok;}
    bool close(){bool ok=true;if(memory.address){ok=api.unmap(memory.address,memory.size)==0;memory.address=nullptr;}if(memory.offset>=0){ok=api.releaseDirect(memory.offset,memory.size)==0 && ok;memory.offset=-1;}return ok;}
    ~PictureAudit(){close();}
};
}
