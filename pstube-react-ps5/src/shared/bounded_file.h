#pragma once
#include <cstdio>

namespace smarttube {
template<class Bytes>
bool readBoundedFile(FILE* file,Bytes& destination,size_t limit){
    char buffer[4096];
    for(;;){
        const size_t count=fread(buffer,1,sizeof(buffer),file);
        if(ferror(file) || destination.size()>limit || count>limit-destination.size())return false;
        destination.insert(destination.end(),buffer,buffer+count);
        if(count<sizeof(buffer))return feof(file)!=0;
    }
}
}
