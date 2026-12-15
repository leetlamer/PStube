#pragma once
#include "../../src/shared/app_storage.h"
#include <stdint.h>
#include <time.h>
#include <stdio.h>
#include <sys/stat.h>
#include <string>
namespace pstube_native {
// URL-keyed compressed image cache. Fixed slots bound disk use to 64 MiB;
// the full key guards collisions, and only public image bytes are persisted.
inline uint64_t nativeIconKey(const std::string& url){uint64_t key=14695981039346656037ull;for(unsigned char c:url){key^=c;key*=1099511628211ull;}return key;}
inline std::string nativeIconPath(uint64_t key){return PSTUBE_CACHE "/icon-"+std::to_string(key%128)+".jpgcache";}
inline size_t nativeReadIcon(const std::string& url,char* out,size_t capacity){auto key=nativeIconKey(url);auto path=nativeIconPath(key);struct stat info{};if(lstat(path.c_str(),&info) || (time(nullptr)>info.st_mtime+7*86400))return 0;FILE* file=appStorage::readFile(path.c_str());if(!file)return 0;uint64_t header[2]{};bool valid=fread(header,sizeof(header),1,file)==1 && header[0]==key && header[1]>0 && header[1]<=capacity && header[1]<=524288;size_t n=valid?fread(out,1,size_t(header[1]),file):0;bool complete=valid && n==header[1] && fgetc(file)==EOF;fclose(file);return complete?n:0;}
inline void nativeWriteIcon(const std::string& url,const char* bytes,size_t count){if(!bytes || count<3 || count>524288 || uint8_t(bytes[0])!=255 || uint8_t(bytes[1])!=216)return;auto key=nativeIconKey(url);auto path=nativeIconPath(key),temporary=path+".tmp";FILE* file=appStorage::writeFile(temporary.c_str());if(!file)return;uint64_t header[]={key,count};bool ok=fwrite(header,sizeof(header),1,file)==1 && fwrite(bytes,1,count,file)==count;int closed=fclose(file);if(ok && !closed)rename(temporary.c_str(),path.c_str());else remove(temporary.c_str());}
}
