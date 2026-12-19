#include "../src/shared/font_compat.h"
#include "../experimental/native-decoder/catalog_stream.h"
#include <cassert>
#include <fstream>
#include <iterator>
#include <set>

static pstube_native::CatalogStream readPage(const std::string& json,size_t chunk){
    pstube_native::CatalogStream parser(nullptr,1000);
    parser.subscriptionFeed();
    for(size_t at=0;at<json.size();at+=chunk){
        const size_t n=std::min(chunk,json.size()-at);
        assert(parser.append(json.data()+at,n)==n);
    }
    assert(parser.finish() && !parser.parseFailures && !parser.oversizedObjects);
    return parser;
}
int main(int argc,char** argv){
    assert(argc>=5);
    assert(smarttube::compatibleGlyph(U'Ｐ')=='P' && smarttube::compatibleGlyph(U'𝒕')=='t');
    assert(smarttube::compatibleGlyph(U'ⓤ')=='u' && smarttube::compatibleGlyph(U'𝟱')=='5');
    for(int i=1;i<argc;++i){
        std::ifstream file(argv[i],std::ios::binary);
        std::string json(std::istreambuf_iterator<char>(file),{});
        auto at=json.find("\"nextContinuationData\"");
        assert(at!=json.npos);
        at=json.find("\"continuation\"",at);
        assert(at!=json.npos);
        at=json.find('"',json.find(':',at))+1;
        const auto expected=json.substr(at,json.find('"',at)-at);
        for(size_t chunk:{1,997,16384}){
            auto parser=readPage(json,chunk);
            assert(parser.continuation==expected && !expected.empty());
            std::set<std::string> channels;
            for(const auto& card:parser.videos)if(!card.channel.empty())channels.insert(card.channel);
            assert(channels.size()>=15);
        }
    }
    const std::string reload=R"({"reloadContinuationData":{"continuation":"reload"}})";
    const std::string next=R"({"nextContinuationData":{"continuation":"next"}})";
    const auto tab=[](bool selected,const std::string& token){
        return R"({"tabRenderer":{"content":{"sectionListRenderer":{"continuations":[)"+token+
            R"(],"contents":[{"shelfRenderer":{"continuations":[{"nextContinuationData":{"continuation":"shelf"}}]}}]}},"selected":)"+
            (selected?"true":"false")+"}}";
    };
    assert(readPage("["+tab(false,next)+","+tab(true,reload)+"]",1).continuation.empty());
    assert(readPage("["+tab(true,next)+","+tab(false,reload)+"]",2).continuation=="next");
    auto result=readPage(R"({"sectionListContinuation":{"contents":[{"videoRenderer":{"videoId":"12345678901","title":{"simpleText":"Video"},"longBylineText":{"simpleText":")"+
        std::string(127,'A')+"雪"+R"("}}}]}})",3);
    assert(result.videos.size()==1 && result.videos.front().channel==std::string(127,'A'));
}
