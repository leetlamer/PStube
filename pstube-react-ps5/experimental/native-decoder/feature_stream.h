#pragma once
#include "../../src/player_features.h"
#include "../../src/shared/tv_oauth.h"
#include "../../src/catalog_shelves.h"
#include <stdint.h>
#include <string.h>
namespace pstube_native {
// Extract bounded renderer objects across arbitrary network chunk boundaries.
// Never retain the entire search document or a DOM for the entire response.
class FeatureStream {
    void (*objectSink)(const char*,const smarttube::Json&,void*)=nullptr;void* sinkContext=nullptr;
    void (*log)(const char*,...);bool quoted=false,escaped=false,capturing=false,discard=false;
    unsigned depth=0,tokenLength=0,expect=0;char token[64]{};const char* pending=nullptr;const char* active=nullptr;
    std::string object;size_t milestone=1024u*1024;
    static const char* renderer(const char* s){for(const char* key:{"commentsEntryPointHeaderRenderer","engagementPanelSectionListRenderer","commentSectionRenderer","commentRenderer","commentEntityPayload","continuationItemRenderer","macroMarkersListRenderer","chapterRenderer","macroMarkersListItemRenderer","videoDetails","playerMicroformatRenderer","playerCaptionsTracklistRenderer","videoPrimaryInfoRenderer","videoMetadataRenderer","slimVideoMetadataRenderer","videoOwnerRenderer","likeButtonRenderer","toggleButtonRenderer","subscribeButtonRenderer","segmentedLikeDislikeButtonViewModel","likeButtonViewModel","dislikeButtonViewModel"})if(!strcmp(key,s))return key;return nullptr;}
    void completed(){++objects;if(discard){++oversizedObjects;return;}smarttube::Json json;std::string error;if(!smarttube::parseJson(object,json,error)){++parseFailures;return;}if(objectSink)objectSink(active,json,sinkContext);smarttube::Json root;root.type=smarttube::Json::Object;root.keys.push_back(active);root.children.push_back(std::move(json));features.next(root);if(!strcmp(active,"playerCaptionsTracklistRenderer")){smarttube::Json wrapper;wrapper.type=smarttube::Json::Object;wrapper.keys.push_back("captions");wrapper.children.push_back(std::move(root));features.player(wrapper);}else features.player(root);}

public:
    static constexpr size_t ObjectLimit=64u*1024,WireLimit=8u*1024*1024;
    size_t received=0,maxRetained=0;unsigned objects=0,oversizedObjects=0,parseFailures=0;bool exceeded=false;
    smarttube::PlayerFeatures features;
    explicit FeatureStream(void (*logger)(const char*,...)=nullptr):log(logger){}
    void setObjectSink(void (*sink)(const char*,const smarttube::Json&,void*),void* context){objectSink=sink;sinkContext=context;}

    bool finish()const{return !exceeded && !capturing && !quoted;}
    size_t append(const char* bytes,size_t count){if(count>WireLimit-received){exceeded=true;return 0;}received+=count;
        for(size_t i=0;i<count;++i){char c=bytes[i];
            if(capturing){if(!discard){if(object.size()>=ObjectLimit)discard=true;else {object.push_back(c);if(object.size()>maxRetained)maxRetained=object.size();}}
                if(quoted){if(escaped)escaped=false;else if(c=='\\')escaped=true;else if(c=='"')quoted=false;}
                else if(c=='"')quoted=true;else if(c=='{'||c=='[')++depth;else if(c=='}'||c==']'){if(!depth)return 0;if(!--depth){completed();capturing=false;object.clear();pending=nullptr;expect=0;}}
                continue;
            }
            if(quoted){if(escaped){escaped=false;tokenLength=sizeof(token);}else if(c=='\\')escaped=true;else if(c=='"'){quoted=false;pending=nullptr;if(tokenLength<sizeof(token)){token[tokenLength]=0;pending=renderer(token);}expect=pending?1:0;}else if(tokenLength<sizeof(token))token[tokenLength++]=c;continue;}
            if(c==' '||c=='\n'||c=='\r'||c=='\t')continue;
            if(expect==1 && c==':'){expect=2;continue;}
            if(expect==2 && c=='{'){active=pending;capturing=true;discard=false;depth=1;quoted=escaped=false;object="{";expect=0;continue;}
            expect=0;pending=nullptr;if(c=='"'){quoted=true;escaped=false;tokenLength=0;}
        }
        if(received>=milestone){if(log)log("catalog_stream_progress received=%zu retained_max=%zu results=%u",received,maxRetained,objects);while(milestone<=received)milestone+=1024u*1024;}return count;
    }
    static size_t write(char* bytes,size_t size,size_t n,void* context){if(size && n>SIZE_MAX/size)return 0;return static_cast<FeatureStream*>(context)->append(bytes,size*n);}
};
}
