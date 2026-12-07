#pragma once
#include <algorithm>
#include "native_transport_retry.h"
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace pstube_native {
// Wire fields follow the SABR request and UMP media definitions used by SmartTube.
struct SabrTrack {
    std::string config,videoId,version,video,audio;
    unsigned client=0,itag=0,bitrate=0,height=0,audioBitrate=128000,audioItag=0;
};
struct SabrPosition {
    uint64_t start=0,duration=0,sequence=0;
    bool valid=false;
};
inline std::string sabrRequestUrl(std::string url,uint64_t number){
    if(!nativeGoogleMediaOrigin(url) || url.size()>16384 || url.find_first_of("#\r\n\\")!=std::string::npos)return {};
    auto query=url.find('?');
    for(size_t at=query;at!=std::string::npos;at=url.find('&',at+1)){
        if(url.compare(at+1,3,"rn="))continue;
        size_t begin=at+4,end=url.find('&',begin);
        url.replace(begin,end==std::string::npos?std::string::npos:end-begin,std::to_string(number));return url;
    }
    return url+(query==std::string::npos?"?rn=":"&rn=")+std::to_string(number);
}
inline std::string sabrConfigBytes(const std::string& encoded){
    if(encoded.size()>32768)return {};
    std::string out;unsigned bits=0,value=0;size_t padding=0;
    for(char c:encoded){
        if(c=='='){++padding;continue;}
        int v=c>='A' && c<='Z'?c-'A':c>='a' && c<='z'?c-'a'+26:c>='0' && c<='9'?c-'0'+52:
              c=='-' || c=='+'?62:c=='_' || c=='/'?63:-1;
        if(v<0 || padding)return {};
        value=(value<<6)|unsigned(v);bits+=6;
        if(bits>=8){bits-=8;out+=char(value>>bits);}
    }
    if(bits==6 || (bits && (value&((1u<<bits)-1))) || padding>2 ||
       (padding && (encoded.size()%4 || padding!=(bits==4?2u:bits==2?1u:0u))))return {};
    return out;
}
inline void sabrVar(std::string& out,uint64_t value){
    while(value>=128){out+=char(128|(value&127));value>>=7;}out+=char(value);
}
inline void sabrNumber(std::string& out,unsigned field,uint64_t value){
    sabrVar(out,field*8);sabrVar(out,value);
}
inline void sabrBytes(std::string& out,unsigned field,const std::string& value){
    sabrVar(out,field*8+2);sabrVar(out,value.size());out+=value;
}
inline std::string sabrFormat(unsigned itag,const std::string& modified,const std::string& tags){
    std::string out;sabrNumber(out,1,itag);
    if(!modified.empty() && modified.size()<=18 && modified.find_first_not_of("0123456789")==std::string::npos){
        uint64_t value=0;for(char c:modified)value=value*10+c-'0';
        if(value)sabrNumber(out,2,value);
    }
    if(!tags.empty() && tags.size()<2048)sabrBytes(out,3,tags);
    return out;
}
inline std::string sabrRequest(const SabrTrack& track,bool probe,uint64_t time,const SabrPosition& last,const std::string& cookie){
    std::string out,state,client,context;
    sabrNumber(state,68,0);sabrVar(state,35*8+5);state.append("\0\0\x80\x3f",4);
    sabrNumber(state,28,time);sabrNumber(state,22,0);sabrNumber(state,23,probe?track.audioBitrate:track.bitrate);
    sabrNumber(state,46,0);sabrNumber(state,40,probe?1:2);
    if(!probe){sabrNumber(state,16,track.height);sabrNumber(state,21,track.height);}
    sabrBytes(out,1,state);
    if(last.valid){
        std::string range;sabrBytes(range,1,track.video);sabrNumber(range,2,last.start);sabrNumber(range,3,last.duration);
        sabrNumber(range,4,last.sequence);sabrNumber(range,5,last.sequence);
        std::string ticks;sabrNumber(ticks,1,last.start);sabrNumber(ticks,2,last.duration);sabrNumber(ticks,3,1000);
        sabrBytes(range,6,ticks);sabrBytes(out,2,track.video);sabrBytes(out,3,range);
    }
    sabrBytes(out,5,track.config);sabrBytes(out,16,track.audio);sabrBytes(out,17,track.video);
    sabrNumber(client,16,track.client);sabrBytes(client,17,track.version);sabrBytes(context,1,client);
    if(!cookie.empty())sabrBytes(context,3,cookie);
    sabrBytes(out,19,context);return out;
}
inline bool sabrReadVar(std::string_view& data,uint64_t& value){
    value=0;
    for(unsigned i=0;i<10 && !data.empty();++i){
        unsigned byte=uint8_t(data.front());data.remove_prefix(1);
        if(i==9 && byte>1)return false;
        value|=uint64_t(byte&127)<<(7*i);if(byte<128)return true;
    }
    return false;
}
inline bool sabrUmpVar(std::string_view& data,uint32_t& value){
    if(data.empty())return false;
    unsigned b=uint8_t(data[0]),n=b<128?1:b<192?2:b<224?3:b<240?4:5;
    if(data.size()<n)return false;
    unsigned bits=n==5?0:8-n;value=b&((1u<<bits)-1);
    for(unsigned i=1;i<n;++i){value|=uint32_t(uint8_t(data[i]))<<bits;bits+=8;}
    data.remove_prefix(n);return true;
}
struct SabrFields {
    struct Field {unsigned id;uint64_t n;std::string_view bytes;};
    std::vector<Field> fields;
    bool parse(std::string_view data){
        while(!data.empty()){
            uint64_t key=0,n=0;if(fields.size()>=128 || !sabrReadVar(data,key) || key<8 || key>UINT32_MAX)return false;
            unsigned wire=key&7;std::string_view bytes;
            if(wire==0){if(!sabrReadVar(data,n))return false;}
            else{
                uint64_t size=0;
                if(wire==2){if(!sabrReadVar(data,size))return false;}
                else if(wire==1 || wire==5)size=wire==1?8:4;else return false;
                if(size>data.size())return false;
                bytes=data.substr(0,size);data.remove_prefix(size);
            }
            fields.push_back({unsigned(key>>3),n,bytes});
        }
        return true;
    }
    uint64_t number(unsigned id,uint64_t fallback=0)const{for(auto& f:fields)if(f.id==id)return f.n;return fallback;}
    std::string_view blob(unsigned id)const{for(auto& f:fields)if(f.id==id)return f.bytes;return {};}
};
struct SabrSegment {
    uint32_t header=0;bool init=false,ended=false,wanted=false;
    uint64_t size=0,expected=0;SabrPosition pos;
    std::vector<std::string_view> chunks;
};
struct SabrReply {
    uint64_t head=0,backoff=0;unsigned failurePart=0,protectionStatus=0,serverRetries=0;bool endOfTrack=false;
    unsigned mediaHeaders=0,mediaParts=0,firstHeaderItag=0;
    bool firstHeaderInit=false;
    bool retryLimitPresent=false;
    std::string redirect,cookie;std::vector<SabrSegment> segments;
    bool mayRetryProtection(unsigned retries)const{
        return failurePart==58 && protectionStatus==2 && retries<std::min(2u,serverRetries);
    }
    bool parse(std::string_view body,const SabrTrack& track,bool headOnly=false){
        unsigned parts=0;
        while(!body.empty()){
            uint32_t type,size;if(++parts>8192 || !sabrUmpVar(body,type) || !sabrUmpVar(body,size) || size>body.size())return false;
            auto payload=body.substr(0,size);body.remove_prefix(size);
            if(type==20 && ++mediaHeaders==1 && headOnly && payload.size()<=65536){
                SabrFields header,format;
                if(header.parse(payload) && format.parse(header.blob(13))){
                    auto itag=format.number(1,header.number(3));
                    if(itag<=UINT32_MAX)firstHeaderItag=unsigned(itag);
                    firstHeaderInit=header.number(8)!=0;
                }
            }
            if(type==21)++mediaParts;
            if(headOnly && (type==20 || type==21 || type==22))continue;
            if(type==21 || type==22){
                uint32_t id;if(!sabrUmpVar(payload,id))return false;
                auto at=std::find_if(segments.rbegin(),segments.rend(),[id](auto& s){return s.header==id && !s.ended;});
                if(at==segments.rend())return false;
                if(type==22){at->ended=true;if(at->wanted && at->expected && at->size!=at->expected)return false;}
                else if(at->wanted){at->size+=payload.size();at->chunks.push_back(payload);}
                continue;
            }
            if(type==62){endOfTrack=true;continue;}
            if(type==44 || type==46){failurePart=type;return false;}
            if(type!=20 && type!=31 && type!=35 && type!=43 && type!=58)continue;
            SabrFields f;if(payload.size()>65536 || !f.parse(payload))return false;
            if(type==31){if(!f.blob(6).empty() && f.blob(6)!=track.videoId)return false;head=f.number(4);if(head>INT64_MAX/1000)return false;}
            if(type==43){if(f.blob(1).size()>16384)return false;redirect=std::string(f.blob(1));}
            if(type==58 && f.number(1)>=2){
                unsigned status=unsigned(std::min<uint64_t>(f.number(1),UINT32_MAX));
                if(status>=protectionStatus){
                    protectionStatus=status;
                    retryLimitPresent=f.number(2,UINT64_MAX)!=UINT64_MAX;
                    auto retries=f.number(2);
                    serverRetries=retries>INT32_MAX?0:unsigned(retries);
                }
                failurePart=type;
            }
            if(type==35){if(f.blob(7).size()>8192 || f.number(4)>30000)return false;cookie=std::string(f.blob(7));backoff=f.number(4);}
            if(type==20){
                if(segments.size()>=64 || f.number(1,UINT64_MAX)>UINT32_MAX)return false;
                SabrFields format,timing;if(!format.parse(f.blob(13)) || !timing.parse(f.blob(15)))return false;
                SabrSegment s;s.header=uint32_t(f.number(1));s.init=f.number(8)!=0;
                s.wanted=format.number(1,f.number(3))==track.itag && (f.blob(2).empty() || f.blob(2)==track.videoId);
                if(s.wanted && f.number(7))return false;
                s.expected=f.number(14);auto scale=timing.number(3);
                auto ms=[&](unsigned field){auto ticks=timing.number(field);return scale && ticks<=UINT64_MAX/1000?ticks*1000/scale:0;};
                s.pos={f.number(11,ms(1)),f.number(12,ms(2)),f.number(9,UINT64_MAX),true};
                if(s.wanted && !s.init && (s.pos.sequence>INT32_MAX || !s.pos.duration || s.pos.duration>60000 || s.pos.start>INT64_MAX/1000))return false;
                segments.push_back(std::move(s));
            }
        }
        if(failurePart)return false;
        for(const auto& s:segments)if(s.wanted && (!s.ended || !s.size))return false;
        return true;
    }
};
}
