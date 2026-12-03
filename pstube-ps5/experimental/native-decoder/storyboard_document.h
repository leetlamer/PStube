#pragma once
#include <string>
#include <cstring>
#include <cstdint>
namespace pstube_native {
// Keep only the small storyboard renderer, not the whole player/ad document.
class StoryboardDocument {
    bool quoted=false,escaped=false,capturing=false;unsigned expect=0,depth=0,length=0;char token[64]{};
public:
    static constexpr size_t WireLimit=4u*1024*1024,ObjectLimit=64u*1024;
    size_t received=0;bool found=false,exceeded=false;std::string object;
    size_t append(const char* bytes,size_t count){if(count>WireLimit-received){exceeded=true;return 0;}received+=count;
        for(size_t i=0;i<count && !found;++i){char c=bytes[i];
            if(capturing){if(object.size()==ObjectLimit){exceeded=true;return 0;}object.push_back(c);
                if(quoted){if(escaped)escaped=false;else if(c=='\\')escaped=true;else if(c=='"')quoted=false;}
                else if(c=='"')quoted=true;else if(c=='{' || c=='[')++depth;else if(c=='}' || c==']'){if(!depth)return 0;if(!--depth){found=true;capturing=false;}}
                continue;
            }
            if(quoted){if(escaped){escaped=false;length=sizeof(token);}else if(c=='\\')escaped=true;else if(c=='"'){quoted=false;expect=0;if(length<sizeof(token)){token[length]=0;if(!strcmp(token,"playerStoryboardSpecRenderer"))expect=1;}}else if(length<sizeof(token))token[length++]=c;continue;}
            if(c==' ' || c=='\n' || c=='\r' || c=='\t')continue;
            if(expect==1 && c==':'){expect=2;continue;}if(expect==2 && c=='{'){capturing=true;depth=1;quoted=escaped=false;object="{";expect=0;continue;}
            expect=0;if(c=='"'){quoted=true;escaped=false;length=0;}
        }return count;
    }
    static size_t write(char* bytes,size_t size,size_t count,void* context){if(size && count>SIZE_MAX/size)return 0;return static_cast<StoryboardDocument*>(context)->append(bytes,size*count);}
};
}
