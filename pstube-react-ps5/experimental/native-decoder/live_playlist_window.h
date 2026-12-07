#pragma once
#include "live_recovery.h"
#include <array>
#include <cstring>
#include <string>
#include <string_view>

namespace pstube_native {
// Compact long DVR playlists to the segments that the live reader can consume.
class NativeLivePlaylist {
    static constexpr size_t MaxLine=16384;
    std::array<std::string,16> tail;
    std::string partial,headers,initialization,pending;
    size_t first=0,count=0,received=0;
    uint64_t sequence=0,removed=0,boundaryOffset=0;
    bool bad=false,ended=false,hasBoundary=false;
    unsigned rejection=0;

    void boundary(){
        removed+=count;
        first=count=0;
        hasBoundary=true;
        boundaryOffset=removed;
    }

    bool consume(std::string_view line){
        if(!line.empty() && line.back()=='\r')line.remove_suffix(1);
        if(line.empty())return true;
        if(line.front()!='#'){
            if(pending.empty())return false;
            size_t slot=(first+count)%tail.size();
            auto& segment=tail[slot];
            segment.clear();
            segment.append(pending).append(line).push_back('\n');
            pending.clear();
            if(count==tail.size()){
                first=(first+1)%tail.size();
                ++removed;
            }else ++count;
        }else if(line.substr(0,8)=="#EXTINF:"){
            pending.assign(line);
            pending.push_back('\n');
        }else if(line.substr(0,22)=="#EXT-X-MEDIA-SEQUENCE:"){
            auto digits=line.substr(22);
            if(digits.empty() || digits.size()>15 || digits.find_first_not_of("0123456789")!=digits.npos)return false;
            sequence=0;
            for(char digit:digits)sequence=sequence*10+unsigned(digit-'0');
        }else if(line=="#EXT-X-ENDLIST"){
            ended=true;
        }else if(line=="#EXT-X-DISCONTINUITY"){
            boundary();
        }else if(line.substr(0,11)=="#EXT-X-MAP:"){
            if(initialization!=line){
                if(count)boundary();
                initialization.assign(line);
            }
        }else if(line.substr(0,17)=="#EXT-X-BYTERANGE:"){
            rejection=1;
            return false;
        }else if(line=="#EXTM3U" || line.substr(0,22)=="#EXT-X-TARGETDURATION:" ||
                 line.substr(0,11)=="#EXT-X-KEY:" || line.substr(0,19)=="#EXT-X-SESSION-KEY:"){
            if(headers.size()+line.size()+1>32768)return false;
            headers.append(line).push_back('\n');
        }
        return true;
    }

public:
    static constexpr size_t WireLimit=16u*1024*1024;
    bool missedBoundary(uint64_t next,uint64_t start)const{return liveWindowChanged(next,start,hasBoundary,sequence+boundaryOffset);}
    size_t wireBytes()const{return received;}
    unsigned rejectionCode()const{return rejection;}

    static size_t write(char* data,size_t size,size_t n,void* context){
        auto& self=*static_cast<NativeLivePlaylist*>(context);
        if(size && n>SIZE_MAX/size)return 0;
        size_t bytes=size*n;
        if(bytes>WireLimit-self.received){self.bad=true;return 0;}
        self.received+=bytes;
        for(size_t pos=0;pos<bytes;){
            const char* start=data+pos;
            auto* end=static_cast<const char*>(std::memchr(start,'\n',bytes-pos));
            size_t length=end?size_t(end-start):bytes-pos;
            if(length>MaxLine-self.partial.size()){self.bad=true;return 0;}
            std::string_view line(start,length);
            if(!end || !self.partial.empty()){
                self.partial.append(line);
                if(!end)break;
                line=self.partial;
            }
            if(!self.consume(line)){self.bad=true;return 0;}
            self.partial.clear();
            pos+=length+1;
        }
        return bytes;
    }

    bool finish(std::string& out){
        if(bad || (!partial.empty() && !consume(partial)) || !count || headers.compare(0,7,"#EXTM3U"))return false;
        partial.clear();
        out=headers;
        if(!initialization.empty())out.append(initialization).push_back('\n');
        out+="#EXT-X-MEDIA-SEQUENCE:"+std::to_string(sequence+removed)+"\n";
        for(size_t i=0;i<count;++i)out+=tail[(first+i)%tail.size()];
        if(ended)out+="#EXT-X-ENDLIST\n";
        return true;
    }
};
}
