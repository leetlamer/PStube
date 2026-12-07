#pragma once
#include "../../src/player_features.h"
namespace pstube_native {
// JSON3 captions are parsed one event at a time; no full caption DOM is retained.
class CaptionStream {
    bool quoted=false,escaped=false,inEvents=false,capturing=false,ended=false;unsigned expect=0,depth=0;std::string token,object;size_t wire=0;
public:
    bool failed=false;std::vector<smarttube::CaptionCue> cues;
    size_t append(const char* bytes,size_t count){if(failed || count>2*1024*1024-wire){failed=true;return 0;}wire+=count;
        for(size_t i=0;i<count;++i){char c=bytes[i];if(capturing){if(object.size()>=16384){failed=true;return 0;}object+=c;if(quoted){if(escaped)escaped=false;else if(c=='\\')escaped=true;else if(c=='"')quoted=false;}else if(c=='"')quoted=true;else if(c=='{' || c=='[')++depth;else if(c=='}' || c==']'){if(!depth){failed=true;return 0;}if(!--depth){smarttube::Json event;std::string error;if(!smarttube::parseJson(object,event,error)){failed=true;return 0;}smarttube::Json root,array;root.type=smarttube::Json::Object;array.type=smarttube::Json::Array;array.children.push_back(std::move(event));root.keys.push_back("events");root.children.push_back(std::move(array));auto items=smarttube::captionCues(root);if(cues.size()+items.size()>5000){failed=true;return 0;}for(auto& item:items){if(item.text.size()>2048)item.text.resize(2048);cues.push_back(std::move(item));}capturing=false;object.clear();}}continue;}
            if(quoted){if(escaped){escaped=false;token.clear();}else if(c=='\\')escaped=true;else if(c=='"'){quoted=false;expect=token=="events"?1:0;}else if(token.size()<32)token+=c;continue;}
            if(inEvents){if(c=='{'){capturing=true;depth=1;object="{";}else if(c==']'){inEvents=false;ended=true;}continue;}
            if(c==' ' || c=='\n' || c=='\r' || c=='\t')continue;if(expect==1 && c==':'){expect=2;continue;}if(expect==2 && c=='['){inEvents=true;expect=0;continue;}expect=0;if(c=='"'){quoted=true;token.clear();}
        }return count;}
    bool finish()const{return !failed && ended && !capturing && !quoted;}
    static size_t write(char* bytes,size_t size,size_t n,void* context){if(size && n>SIZE_MAX/size)return 0;return static_cast<CaptionStream*>(context)->append(bytes,size*n);}
};
}
