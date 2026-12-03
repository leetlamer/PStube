#include "storyboard_document.h"
#include "../../src/shared/json.h"
#include <cassert>
#include <cstdio>
int main(){using namespace pstube_native;
    const std::string input="{\"description\":\"not a key: \\\"playerStoryboardSpecRenderer\\\"\",\"padding\":\""+std::string(400000,'x')+"\",\"storyboards\":{\"playerStoryboardSpecRenderer\":{\"spec\":\"https://i.ytimg.com/sb/test/$N.jpg|48#27#100#10#10#0#default#sig\",\"nested\":[{\"quoted\":\"}\\\"\"}]}}}";
    for(size_t chunk:{1u,2u,7u,4096u}){StoryboardDocument stream;for(size_t at=0;at<input.size();at+=chunk){size_t n=std::min(chunk,input.size()-at);assert(stream.append(input.data()+at,n)==n);}assert(stream.found && stream.object.size()<300 && stream.received==input.size());smarttube::Json object;std::string error;assert(smarttube::parseJson(stream.object,object,error) && object.string("spec").find("https://i.ytimg.com/sb/")==0);}
    StoryboardDocument big;std::string oversized="{\"playerStoryboardSpecRenderer\":{\"spec\":\""+std::string(70000,'x');assert(!big.append(oversized.data(),oversized.size()) && big.exceeded);
    StoryboardDocument wire;std::string data(StoryboardDocument::WireLimit+1,'x');assert(!wire.append(data.data(),data.size()));puts("PASS: chunked/escaped storyboard extraction retains only bounded renderer and rejects object/wire overflow");}
