#include "../experimental/native-decoder/player_response_stream.h"
#include <cassert>
using namespace pstube_native;

int main(){
    const std::string doc=R"({"playabilityStatus":{"status":"OK"},"videoDetails":{"videoId":"test","isLive":true},"streamingData":{"serverAbrStreamingUrl":"https://edge.googlevideo.com/videoplayback?x=1","adaptiveFormats":[{"itag":315,"mimeType":"video/webm; codecs=\"vp09.00.51.08\"","width":3840,"height":2160,"fps":60},{"itag":308,"mimeType":"video/webm; codecs=\"vp09.00.50.08\"","width":2560,"height":1440,"fps":60},{"itag":140,"bitrate":96000,"mimeType":"audio/mp4; codecs=\"mp4a.40.2\""}]},"playerConfig":{"mediaCommonConfig":{"mediaUstreamerRequestConfig":{"videoPlaybackUstreamerConfig":"-__v"}}}})";
    PlayerResponseStream parser;
    for(char c:doc)assert(parser.append(&c,1)==1);
    assert(parser.finish());auto info=smarttube::playerInfo(parser.root);
    smarttube::Request req;req.clientNumber="5";req.clientVersion="1.2";LiveAdaptiveVideo best;
    auto paired=info;
    auto low=info.streams.back();
    low.itag=139;low.mime="audio/mp4; codecs=\"mp4a.40.5\"";low.bitrate=48000;
    paired.streams.push_back(low);
    auto audioFormat=[&](){
        LiveAdaptiveVideo route;
        considerLiveSabr(route,paired,req,1440);
        assert(route.sabr.itag==308);
        SabrFields body,audio;
        assert(body.parse(sabrRequest(route.sabr,true,0,{},{})) && audio.parse(body.blob(16)));
        assert(audio.number(1)==route.sabr.audioItag);
        return route.sabr.audioItag;
    };
    assert(audioFormat()==140);
    std::reverse(paired.streams.begin(),paired.streams.end());
    assert(audioFormat()==140);
    paired.streams.front().audioDefault=true;
    assert(audioFormat()==139);
    paired.streams.front().autoDubbed=true;
    assert(audioFormat()==140);
    considerLiveSabr(best,info,req,1440);assert(best.quality()==1440 && best.sabr.itag==308);
    considerLiveSabr(best,info,req,2160);assert(best.quality()==2160 && best.sabr.itag==315);
    SabrFields headRequest,headState;
    assert(headRequest.parse(sabrRequest(best.sabr,true,0,{},{})) && headState.parse(headRequest.blob(1)));
    assert(headState.number(23)==96000 && headState.number(40)==1);
    auto t=best.sabr;assert(t.config==std::string("\xfb\xff\xef",3));
    assert(sabrRequestUrl(best.url+"&rn=3&y=2",17)==best.url+"&rn=17&y=2");
    assert(sabrConfigBytes("A").empty() && sabrConfigBytes("AA=B").empty());
    assert(sabrRequestUrl("https://invalid.example/path",1).empty());
    assert(nativeGoogleMediaOrigin("https://r1.googlevideo.com:443/video") && !nativeGoogleMediaOrigin("https://r1.googlevideo.com:444/video"));
    SabrPosition pos{3000,1000,3,true};
    auto body=sabrRequest(t,false,4000,pos,"cookie");
    SabrFields f,state,context,buffer,format,ticks;
    assert(f.parse(body) && state.parse(f.blob(1)) && context.parse(f.blob(19)) && buffer.parse(f.blob(3)));
    assert(format.parse(f.blob(17)) && format.number(1)==315 && state.number(28)==4000 && state.number(40)==2);
    assert(ticks.parse(buffer.blob(6)) && ticks.number(1)==3000 && context.blob(3)=="cookie");
    auto part=[](int type,const std::string& payload){assert(payload.size()<128);return char(type)+std::string(1,char(payload.size()))+payload;};
    std::string header;sabrNumber(header,1,5);sabrBytes(header,13,t.video);sabrNumber(header,9,3);
    sabrNumber(header,11,3000);sabrNumber(header,12,1000);sabrNumber(header,14,4);
    std::string segment=part(20,header)+part(21,std::string(1,5)+"webm")+part(22,std::string(1,5));
    SabrReply good;assert(good.parse(segment,t) && good.segments[0].chunks[0]=="webm");
    SabrReply truncated;assert(!truncated.parse(std::string_view(segment).substr(0,segment.size()-1),t));
    std::string required;sabrNumber(required,1,3);
    SabrReply denied;assert(!denied.parse(part(58,required),t) && denied.failurePart==58);
    std::string pending,head;
    sabrNumber(pending,1,2);sabrNumber(pending,2,4);sabrNumber(head,4,20000);
    SabrReply wait;
    assert(!wait.parse(part(31,head)+part(58,pending),t,true));
    assert(wait.protectionStatus==2 && wait.mayRetryProtection(0) && wait.mayRetryProtection(1) && !wait.mayRetryProtection(2));
    assert(wait.retryLimitPresent && wait.head==20000);
    SabrReply mixed;
    assert(!mixed.parse(part(31,head)+segment+part(58,pending)+part(58,required),t,true));
    assert(mixed.firstHeaderItag==315 && !mixed.firstHeaderInit && mixed.segments.empty());
    assert(mixed.protectionStatus==3 && !mixed.mayRetryProtection(0));
    std::string noGrant;sabrNumber(noGrant,1,2);
    SabrReply ungranted;assert(!ungranted.parse(part(58,noGrant),t) && !ungranted.mayRetryProtection(0));
    assert(!ungranted.retryLimitPresent && mixed.mediaHeaders==1 && mixed.mediaParts==1);
    LiveAdaptiveVideo direct;
    for(auto& stream:info.streams)if(stream.itag==308){
        stream.url="https://edge.googlevideo.com/videoplayback?live=1";
        stream.hasDvrWindow=true;
    }
    considerLiveRoutes(best,direct,info,req,2160);
    assert(best.sabr.itag==315 && direct.quality()==1440 && !direct.sabr.itag);
    for(auto& stream:info.streams)if(stream.itag==315)stream.url="https://edge.googlevideo.com/videoplayback?live=1";
    LiveAdaptiveVideo intermediate;
    for(unsigned i=0;i<2;++i){
        direct={};intermediate={};
        considerLiveRoutes(best,direct,info,req,2160,&intermediate);
        assert(intermediate.quality()==1440 && intermediate.vp9 && !intermediate.sabr.itag);
        std::reverse(info.streams.begin(),info.streams.end());
    }
    assert(best.quality()==2160 && !best.sabr.itag && direct.quality()==2160);
    // A supplied 1080p VP9 segment route can replace 1080p AVC at the same fps.
    smarttube::PlayerInfo hd;hd.status="OK";hd.live=true;
    auto stream=info.streams.front();stream.width=1920;stream.height=1080;stream.fps=60;
    stream.url="https://edge.googlevideo.com/videoplayback?live=1";hd.streams={stream};
    LiveAdaptiveVideo hdRoute;considerLiveAdaptive(hdRoute,hd,"host",1080);
    assert(hdRoute.vp9 && preferLiveVideo(hdRoute,1080,60,false,1080));
    assert(!preferLiveVideo(hdRoute,1080,60,true,1080));
    hdRoute.fps=30;assert(!preferLiveVideo(hdRoute,1080,60,false,1080));
    hd.streams.front().width=1280;hd.streams.front().height=720;
    hdRoute={};considerLiveAdaptive(hdRoute,hd,"host",2160);
    assert(hdRoute.quality()==720 && preferLiveVideo(hdRoute,720,60,false,2160));
    assert(!preferLiveVideo(hdRoute,1080,30,false,2160));
    for(auto& f:info.streams){
        if(f.itag==308){f.height=1080;f.width=1920;f.mime="video/mp4; codecs=\"vp09.00.41.08\"";f.url.clear();}
    }
    best={};considerLiveSabr(best,info,req,1080);
    assert(best.sabr.itag==308 && !preferLiveVideo(best,1080,60,false,1080));
    assert(!preferLiveVideo(best,1080,60,true,1080));
    assert(preferLiveVideo(best,720,60,false,1080));
    info.sabr.clear();best={};considerLiveSabr(best,info,req,2160);assert(!best.quality());
}
