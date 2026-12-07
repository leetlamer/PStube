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
    size_t received=0;
    void inspect(const std::string& part){
        if(readPageVisitor && pageVisitor.empty()){
            constexpr char key[]="\"VISITOR_DATA\"";
            auto at=part.find(key);
            if(at!=part.npos){
                auto colon=part.find_first_not_of(" \t\r\n",at+sizeof(key)-1);
                auto quote=colon!=part.npos && part[colon]==':'?part.find_first_not_of(" \t\r\n",colon+1):part.npos;
                if(quote!=part.npos && part[quote]=='"'){
                    auto end=part.find('"',quote+1);
                    if(end!=part.npos && end>quote+1 && end-quote-1<=1024){
                        auto value=part.substr(quote+1,end-quote-1);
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
                if(end!=std::string::npos && end-pos==5 && part[pos]!='0')timestamp=unsigned(strtoul(part.substr(pos,5).c_str(),nullptr,10));
            }
        }
        if(script.empty()){
            size_t pos=part.find("/s/player/"),end=part.find(".js",pos);
            if(pos!=std::string::npos && end!=std::string::npos && end+3-pos<=256){
                std::string path=part.substr(pos,end+3-pos);
                if(path.find("..")==std::string::npos && path.find_first_not_of("/.-_ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789")==std::string::npos)script=path;
            }
        }
        const std::string key="\"INNERTUBE_CLIENT_VERSION\"";
        if(version.empty()){
            size_t at=part.find(key);
            if(at!=std::string::npos){at=part.find_first_not_of(" \t\n\r:",at+key.size());
                if(at!=std::string::npos && part[at]=='"'){size_t end=part.find('"',++at);if(end!=std::string::npos && end-at<=32){
                    auto found=part.substr(at,end-at);if(found.rfind("7.",0)==0 && found.find_first_not_of("0123456789.")==std::string::npos)version=found;
                }}
            }
        }
    }
    static size_t write(char* data,size_t a,size_t b,void* opaque){
        auto& self=*static_cast<HistoryTvConfig*>(opaque);
        if(a && b>SIZE_MAX/a)return 0;
        size_t n=a*b;if(n>8u*1024*1024-self.received)return 0;self.received+=n;
        std::string window=std::move(self.tail);window.append(data,n);self.inspect(window);
        size_t overlap=self.readPageVisitor && self.pageVisitor.empty()?1280:512;
        self.tail=window.substr(window.size()>overlap?window.size()-overlap:0);return n;
    }
};
}
