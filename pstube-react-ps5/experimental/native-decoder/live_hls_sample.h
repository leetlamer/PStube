#pragma once
#include "live_playlist_window.h"
#include <array>
#include <cstring>

namespace pstube_native {
struct LiveDecoderSample {
    const unsigned char* data;
    size_t bytes;
    unsigned width,height,fps=30;
    std::string playlistUrl() const {return "https://fixture.invalid/"+std::to_string(height)+"/index.m3u8";}
};

// Only the two app-owned, six-fragment fMP4 clips use this in-memory transport.
class LiveSamplePlaylist {
    const LiveDecoderSample* sample=nullptr;
    std::array<size_t,7> offsets{};
    unsigned published=2;
public:
    static constexpr const char* origin="https://fixture.invalid/master.m3u8";
    static std::string master(unsigned sourceHeight){
        std::string result= "#EXTM3U\n#EXT-X-STREAM-INF:BANDWIDTH=3000000,RESOLUTION=2560x1440,FRAME-RATE=60,CODECS=\"vp09.00.50.08,mp4a.40.2\"\n1440/index.m3u8\n";
        if(sourceHeight==2160)result+="#EXT-X-STREAM-INF:BANDWIDTH=6000000,RESOLUTION=3840x2160,FRAME-RATE=60,CODECS=\"vp09.00.51.08,mp4a.40.2\"\n2160/index.m3u8\n";
        return result;
    }
    bool open(const LiveDecoderSample& clip){
        size_t pos=0;
        auto box=[&](const char* type){
            if(clip.bytes-pos<8 || memcmp(clip.data+pos+4,type,4))return false;
            auto* b=clip.data+pos;
            uint32_t length=(uint32_t(b[0])<<24)|(uint32_t(b[1])<<16)|(uint32_t(b[2])<<8)|b[3];
            if(length<8 || length>clip.bytes-pos)return false;
            pos+=length;return true;
        };
        if(!clip.data || !box("ftyp") || !box("moov"))return false;
        for(unsigned i=0;i<6;++i){
            offsets[i]=pos;
            if(!box("moof") || !box("mdat"))return false;
        }
        offsets[6]=pos;
        sample=&clip;return true;
    }
    bool playlist(const std::string& url,NativeLivePlaylist& parser){
        if(!sample || url!=sample->playlistUrl())return false;
        if(published<6)++published;
        const unsigned first=published-3;
        std::string body="#EXTM3U\n#EXT-X-VERSION:7\n#EXT-X-TARGETDURATION:1\n#EXT-X-MEDIA-SEQUENCE:"+std::to_string(first)+"\n#EXT-X-MAP:URI=\"init.mp4\"\n";
        for(unsigned i=first;i<published;++i)body+="#EXTINF:1,\n"+std::to_string(i)+".m4s\n";
        if(published==6)body+="#EXT-X-ENDLIST\n";
        return NativeLivePlaylist::write(body.data(),1,body.size(),&parser)==body.size();
    }
    template<class Writer> bool transfer(const std::string& url,Writer write,void* context)const{
        if(!sample)return false;
        auto root=sample->playlistUrl();root.resize(root.rfind('/')+1);
        if(url.compare(0,root.size(),root)!=0)return false;
        auto name=url.substr(root.size());
        size_t first=0,end=offsets[0];
        if(name!="init.mp4"){
            if(name.size()!=5 || name.substr(1)!=".m4s" || name[0]<'0' || name[0]>='0'+int(published))return false;
            auto i=unsigned(name[0]-'0');first=offsets[i];end=offsets[i+1];
        }
        while(first<end){
            size_t n=std::min<size_t>(32768,end-first);
            auto data=reinterpret_cast<const char*>(sample->data+first);
            if(write(const_cast<char*>(data),1,n,context)!=n)return false;
            first+=n;
        }
        return true;
    }
};
}
