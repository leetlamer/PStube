#include "../experimental/native-decoder/player_response_stream.h"
#include <atomic>
#include <cassert>
#include <cstdarg>
#include <cstring>
#include <memory>
#include <fstream>
#include <iterator>
#include <curl/curl.h>
extern "C" {
#include <libavutil/error.h>
}
namespace pstube_native {
using Log=void(*)(const char*,...);
static void quiet(const char*,...){}
static void sceKernelUsleep(unsigned){}
static std::vector<std::string> replies;
static std::vector<std::string> requests;
static bool ytFetch(const smarttube::Request& request,std::string&,Log,std::atomic<bool>*,size_t,
                    curl_write_callback write,void* opaque,long,CURLSH*,CURL*,bool,void*,void*,long* status){
    assert(nativeGoogleMediaOrigin(request.url) && !request.httpGet && request.authorization.empty());
    assert(requests.size()<replies.size());
    const auto& reply=replies[requests.size()];
    requests.push_back(request.body);*status=200;
    if(reply=="403"){*status=403;return false;}
    for(char c:reply)if(write(&c,1,1,opaque)!=1)return false;
    return true;
}
static std::string part(unsigned type,const std::string& payload){
    size_t size=payload.size();std::string result(1,char(type));
    assert(size<(1u<<21));
    if(size<128)result+=char(size);
    else if(size<(1u<<14)){result+=char(128|(size&63));result+=char(size>>6);}
    else{result+=char(192|(size&31));result+=char(size>>5);result+=char(size>>13);}
    return result+payload;
}
static std::string media(unsigned itag,unsigned seq,bool init,const std::string& bytes){
    std::string header;
    sabrNumber(header,1,1);sabrNumber(header,3,itag);sabrNumber(header,8,init);
    sabrNumber(header,9,seq);sabrNumber(header,11,seq*1000);sabrNumber(header,12,1000);
    sabrNumber(header,14,bytes.size());
    return part(20,header)+part(21,std::string(1,1)+bytes)+part(22,std::string(1,1));
}
}
#include "../experimental/native-decoder/vod_sabr_input.h"
using namespace pstube_native;

int main(int argc,char** argv){
    const std::string page=R"({"playabilityStatus":{"status":"OK"},"videoDetails":{"videoId":"test","isLive":false},"streamingData":{"serverAbrStreamingUrl":"https://edge.googlevideo.com/videoplayback?x=1","adaptiveFormats":[{"itag":247,"width":1280,"height":720,"fps":30,"mimeType":"video/webm; codecs=\"vp9\""},{"itag":140,"mimeType":"audio/mp4; codecs=\"mp4a.40.2\""}]},"playerConfig":{"mediaCommonConfig":{"mediaUstreamerRequestConfig":{"videoPlaybackUstreamerConfig":"aGVsbG8="}}}})";
    PlayerResponseStream parser;
    for(char c:page)assert(parser.append(&c,1)==1);
    assert(parser.finish());
    auto info=smarttube::playerInfo(parser.root);
    smarttube::Request req;
    req.clientNumber="1";req.clientVersion="2.20261206.00.00";req.userAgent=smarttube::serviceRequest("browse",{}, {},smarttube::WebSafari).userAgent;
    LiveAdaptiveVideo offer;
    chooseSabrPair(offer,info,req,2160,true);
    assert(offer.sabr.itag==247 && offer.sabr.audioItag==140 && offer.sabr.config=="hello");
    auto first=info;first.status="UNPLAYABLE";LiveAdaptiveVideo refused;
    chooseSabrPair(refused,first,req,2160,true);assert(refused.url.empty());
    first=info;first.sabr.clear();chooseSabrPair(refused,first,req,2160,true);assert(refused.url.empty());
    first=info;first.live=true;chooseSabrPair(refused,first,req,2160,true);assert(refused.url.empty());
    first=info;first.sabrConfig.clear();chooseSabrPair(refused,first,req,2160,true);assert(refused.url.empty());

    uint8_t scratch[4096],out[3];std::atomic<bool> stop{false};
    for(bool audio:{false,true}){
        unsigned itag=audio?140:247;
        std::string meta;sabrBytes(meta,1,"test");sabrBytes(meta,2,sabrFormat(itag,"",""));sabrNumber(meta,4,5);
        replies={media(itag,0,true,"init")+media(itag,4,false,"first"),
                 media(itag,0,true,"init")+media(itag,4,false,"first")+media(itag,5,false,"second")+part(42,meta)};
        requests.clear();
        VodSabrInput reader;
        assert(reader.open(offer,audio,4200,scratch,sizeof(scratch),quiet));
        uint64_t wire=0;std::string decoded;
        for(;;){int n=VodSabrInput::read(&reader,out,sizeof(out),stop,wire);if(n==AVERROR_EOF)break;
            assert(n>0);decoded.append(reinterpret_cast<char*>(out),n);}
        assert(decoded=="initfirstsecond" && requests.size()==2 && wire==replies[0].size()+replies[1].size());
        SabrFields req1,req2,state1,state2,range;
        assert(req1.parse(requests[0]) && req2.parse(requests[1]) && state1.parse(req1.blob(1)) &&
               state2.parse(req2.blob(1)) && range.parse(req2.blob(3)));
        assert(state1.number(28)==4200 && state1.number(40)==(audio?1:2));
        assert(state2.number(28)==5000 && range.number(4)==4 && range.number(5)==4);
    }
    std::string denied;sabrNumber(denied,1,3);
    for(auto bad:{media(247,0,false,"noinit"),media(247,0,true,"init")+media(247,1,false,"one")+media(247,3,false,"gap"),
                  media(247,0,true,"init")+part(58,denied)}){
        requests.clear();replies={bad};uint64_t wire=0;VodSabrInput reader;
        assert(reader.open(offer,false,0,scratch,sizeof(scratch),quiet));
        assert(VodSabrInput::read(&reader,out,sizeof(out),stop,wire)<0 && requests.size()==1);
        assert(!reader.startDenied);
        stop=true;assert(VodSabrInput::read(&reader,out,sizeof(out),stop,wire)==AVERROR_EXIT);stop=false;
    }
    for(bool audio:{false,true}){
        requests.clear();replies={"403"};
        uint64_t wire=0;
        VodSabrInput reader;
        assert(reader.open(offer,audio,0,scratch,sizeof(scratch),quiet));
        assert(VodSabrInput::read(&reader,out,sizeof(out),stop,wire)<0);
        assert(reader.startDenied==!audio && !wire);
    }
    if(argc==5){
        bool audio=std::string(argv[1])=="audio";unsigned itag=audio?140:247;
        auto load=[](const char* path){
            std::ifstream in(path,std::ios::binary);assert(in);
            return std::string(std::istreambuf_iterator<char>(in),std::istreambuf_iterator<char>());
        };
        const auto init=load(argv[2]),segment=load(argv[3]);
        assert(!init.empty() && !segment.empty());
        requests.clear();replies={media(itag,0,true,init),media(itag,0,false,segment)+part(62,{})};
        std::vector<char> buffer(std::max(replies[0].size(),replies[1].size()));
        VodSabrInput reader;
        assert(reader.open(offer,audio,0,buffer.data(),buffer.size(),quiet));
        std::ofstream result(argv[4],std::ios::binary);assert(result);
        uint8_t bytes[4096];uint64_t wire=0;
        for(;;){int n=VodSabrInput::read(&reader,bytes,sizeof(bytes),stop,wire);if(n==AVERROR_EOF)break;
            assert(n>0);result.write(reinterpret_cast<char*>(bytes),n);}
        assert(requests.size()==2);
    }
}
