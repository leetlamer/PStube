#pragma once
#include <cstdlib>
#include <cstring>
#include <cstdint>
#include <string>
#include <utility>
namespace pstube_native {
// Read only public player version metadata. Keep a small overlap for tokens split across HTTP chunks.
struct HistoryTvConfig {
    unsigned timestamp=0;
    bool readPageVisitor=false;
    std::string pageVisitor;
    std::string script,version,tail;
    bool configuredScript=false,livingRoomOnly=false;
    size_t received=0;
    void inspectConfiguredScript(const std::string& part){
        // SmartTube AppInfo.player_url and TvConfig's living-room watch script.
        size_t begin=0;
        if(livingRoomOnly){
            begin=part.find("\"WEB_PLAYER_CONTEXT_CONFIG_ID_LIVING_ROOM_WATCH\"");
            if(begin==part.npos)return;
        }
        for(const char* key:{"\"player_url\"","\"PLAYER_JS_URL\"","\"jsUrl\""}){
            size_t cursor=begin;
            while((cursor=part.find(key,cursor))!=part.npos){
                cursor+=strlen(key);
                size_t colon=part.find_first_not_of(" \t\r\n",cursor);
                if(colon==part.npos || part[colon]!=':')continue;
                size_t quote=part.find_first_not_of(" \t\r\n",colon+1);
                if(quote==part.npos || part[quote]!='"')continue;
                size_t start=quote+1,end=part.find('"',start);
                if(end==part.npos || end-start>512 || end-start<13 || part.compare(end-3,3,".js"))continue;
                auto path=part.substr(start,end-start);
                for(size_t i=0;(i=path.find("\\/",i))!=path.npos;)path.erase(i,1);
                if(path.rfind("https://www.youtube.com/",0)==0)path.erase(0,23);
                if(path.size()>256 || path.rfind("/s/player/",0)!=0)continue;
                if(path.find("..")!=path.npos || path.find_first_not_of("/.-_ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789")!=path.npos)continue;
                script=std::move(path);
                configuredScript=true;
                return;
            }
        }
    }
    void inspect(const std::string& part){
        if(readPageVisitor && pageVisitor.empty()){
            const char* key=part.find("\"visitorData\"")!=part.npos?"\"visitorData\"":"\"VISITOR_DATA\"";
            auto at=part.find(key);
            if(at!=part.npos){
                auto colon=part.find_first_not_of(" \t\r\n",at+strlen(key));
                auto quote=colon!=part.npos && part[colon]==':'?part.find_first_not_of(" \t\r\n",colon+1):part.npos;
                if(quote!=part.npos && part[quote]=='"'){
                    auto end=part.find('"',quote+1);
                    if(end!=part.npos && end>quote+1 && end-quote-1<=1024){
                        auto value=part.substr(quote+1,end-quote-1);
                        for(size_t i=0;(i=value.find("\\u003d",i))!=value.npos;)value.replace(i,6,"=");
                        if(value.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_-.~%+/=")==value.npos)
                            pageVisitor=std::move(value);
                    }
                }
            }
        }
        for(auto marker:{"\"STS\"","\"signatureTimestamp\"","signatureTimestamp"}){
            size_t at=0;
            while(!timestamp && (at=part.find(marker,at))!=std::string::npos){
                at+=strlen(marker);size_t pos=part.find_first_not_of(" \t\r\n",at);
                if(pos==std::string::npos || part[pos]!=':')continue;
                pos=part.find_first_not_of(" \t\r\n",pos+1);
                if(pos==std::string::npos)continue;
                size_t end=part.find_first_not_of("0123456789",pos);
                if(end!=part.npos && (end-pos==5 || end-pos==8) && part[pos]!='0' &&
                   strchr(",};) \t\r\n",part[end]))
                    timestamp=unsigned(strtoul(part.substr(pos,end-pos).c_str(),nullptr,10));
            }
        }
        if(!configuredScript)inspectConfiguredScript(part);
        // Some pages publish only the CONTEXT form of the client version.
        for(const char* key:{"\"INNERTUBE_CLIENT_VERSION\"","\"INNERTUBE_CONTEXT_CLIENT_VERSION\"" }){
            size_t at=part.find(key);
            if(at==part.npos)continue;
            at=part.find_first_not_of(" \t\r\n",at+strlen(key));
            if(at==part.npos || part[at]!=':')continue;
            at=part.find_first_not_of(" \t\r\n",at+1);
            if(at==part.npos)continue;
            if(!version.empty() || part[at]!='"')continue;
            const size_t end=part.find('"',at+1);
            if(end==part.npos || end-at>33)continue;
            auto value=part.substr(at+1,end-at-1);
            if(value.size()>2 && value.rfind("7.",0)==0 &&
               value.find_first_not_of("0123456789.")==value.npos)version=std::move(value);
        }
    }
    static size_t write(char* data,size_t a,size_t b,void* opaque){
        auto& self=*static_cast<HistoryTvConfig*>(opaque);
        if(a && b>SIZE_MAX/a)return 0;
        size_t n=a*b;if(n>8u*1024*1024-self.received)return 0;self.received+=n;
        std::string window=std::move(self.tail);window.append(data,n);self.inspect(window);
        size_t overlap=self.livingRoomOnly?4096:self.readPageVisitor && self.pageVisitor.empty()?1280:768;
        self.tail=window.substr(window.size()>overlap?window.size()-overlap:0);return n;
    }
};
}
