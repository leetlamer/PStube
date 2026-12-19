#pragma once
#include "../../src/shared/app_storage.h"
#include "native_icon_cache.h"
#include "../../src/shared/json.h"
#include "../../src/shared/core.h"
#include <time.h>
namespace pstube_native {
inline std::string nativeMetadataPath(const std::string& id,const std::string& base){return cacheSlotPath(CacheKind::Metadata,unsigned(nativeIconKey(id)%metadataSlots),base);}
inline bool nativeReadMetadata(const std::string& id,smarttube::Video& out,const std::string& base=PSTUBE_CACHE){
    if(id.size()!=11)return false;
    FILE* file=appStorage::readFile(nativeMetadataPath(id,base).c_str());
    if(!file)return false;
    char bytes[metadataLimit+1];
    size_t n=fread(bytes,1,sizeof(bytes),file);
    bool failed=ferror(file);
    fclose(file);
    smarttube::Json json;
    std::string error;
    if(failed || !n || n>metadataLimit || !smarttube::parseJson(std::string(bytes,n),json,error)){
        ++metadataReads.invalid;
        return false;
    }
    if(json.string("id")!=id)return false;
    auto saved=strtoull(json.string("saved").c_str(),nullptr,10);
    auto now=time(nullptr);
    if(!saved || (now>0 && uint64_t(now)>saved+86400))return false;
    metadataReads.record(n);
    out.id=id;out.title=json.string("title");out.channel=json.string("channel");
    out.views=json.string("views");out.published=json.string("published");
    out.likes=json.string("likes");out.dislikes=json.string("dislikes");
    out.subscribers=json.string("subscribers");
    return true;
}
inline void nativeWriteMetadata(const smarttube::Video& video,const std::string& base=PSTUBE_CACHE){if(video.id.size()!=11)return;std::string body="{\"id\":"+smarttube::quoteJson(video.id)+",\"saved\":"+smarttube::quoteJson(std::to_string(time(nullptr)));for(auto field:{std::make_pair("title",&video.title),{"channel",&video.channel},{"views",&video.views},{"published",&video.published},{"likes",&video.likes},{"dislikes",&video.dislikes},{"subscribers",&video.subscribers}})body+=",\""+std::string(field.first)+"\":"+smarttube::quoteJson(field.second->substr(0,1200));body+='}';if(body.size()>metadataLimit)return;auto path=nativeMetadataPath(video.id,base),temp=path+".tmp";FILE* file=appStorage::writeFile(temp.c_str());if(!file)return;bool ok=fwrite(body.data(),1,body.size(),file)==body.size();int closed=fclose(file);if(!ok || closed || rename(temp.c_str(),path.c_str()))unlink(temp.c_str());}
}
