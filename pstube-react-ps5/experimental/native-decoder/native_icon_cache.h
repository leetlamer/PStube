#pragma once
#include "cache_maintenance.h"
#include <stdint.h>
#include <time.h>
#include <stdio.h>
#include <sys/stat.h>
#include <string>
namespace pstube_native {
// URL-keyed compressed image cache. Fixed slots bound disk use to 64 MiB;
// the full key guards collisions, and only public image bytes are persisted.
inline uint64_t nativeIconKey(const std::string& url){uint64_t key=14695981039346656037ull;for(unsigned char c:url){key^=c;key*=1099511628211ull;}return key;}
inline std::string nativeIconPath(uint64_t key){return cacheSlotPath(CacheKind::Images,unsigned(key%imageSlots));}
inline size_t nativeReadIcon(const std::string& url,char* out,size_t capacity){
    auto key=nativeIconKey(url);
    auto path=nativeIconPath(key);
    struct stat info{};
    if(!out)return 0;
    FILE* file=appStorage::readFile(path.c_str(),&info);
    if(!file){
        if(errno!=ENOENT)++imageReads.openErrors;
        return 0;
    }
    auto now=time(nullptr);
    if(now>0 && info.st_mtime>0 && info.st_mtime<now-7*86400){fclose(file);return 0;}
    uint64_t header[2]{};
    bool valid=fread(header,sizeof(header),1,file)==1 && header[1]>=3 && header[1]<=524288;
    if(valid && (header[0]!=key || header[1]>capacity)){fclose(file);return 0;}
    size_t n=valid?fread(out,1,size_t(header[1]),file):0;
    bool complete=valid && n==header[1] && fgetc(file)==EOF && !ferror(file) &&
                  uint8_t(out[0])==255 && uint8_t(out[1])==216;
    fclose(file);
    if(!complete){++imageReads.invalid;return 0;}
    imageReads.record(n);
    return n;
}
inline void nativeWriteIcon(const std::string& url,const char* bytes,size_t count){if(!bytes || count<3 || count>524288 || uint8_t(bytes[0])!=255 || uint8_t(bytes[1])!=216)return;auto key=nativeIconKey(url);auto path=nativeIconPath(key),temporary=path+".tmp";FILE* file=appStorage::writeFile(temporary.c_str());if(!file)return;uint64_t header[]={key,count};bool ok=fwrite(header,sizeof(header),1,file)==1 && fwrite(bytes,1,count,file)==count;int closed=fclose(file);if(!ok || closed || rename(temporary.c_str(),path.c_str()))unlink(temporary.c_str());}
}
