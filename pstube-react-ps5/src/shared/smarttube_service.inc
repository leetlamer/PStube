// Native port of MediaServiceCore AppClient, QueryBuilder and VideoInfoApi.
// Copyright (c) 2020-present yuliskov. See licenses/MediaServiceCore.txt.
namespace smarttube {
namespace {
struct AppClient {
    const char *tag,*name,*version,*number,*agent,*model,*os,*browser,*browserVersion;
};
constexpr AppClient clients[]={
#include "../generated/smarttube_clients.inc"
};
static_assert(sizeof(clients)/sizeof(AppClient)==Ios+1);

Request queryBuilder(Client client,const std::string& endpoint,const std::string& visitor,
                     const PlaybackContext* playback) {
    const auto& p=clients[client];
    Request out;
    out.url="https://www.youtube.com/youtubei/v1/"+endpoint;
    out.userAgent=p.agent;
    out.clientName=p.name;
    out.clientNumber=p.number;
    out.clientVersion=p.version;
    if(playback && client==Tv){
        const auto& version=playback->version;
        if(version.size()>2 && version.size()<=32 && version.rfind("7.",0)==0 &&
           version.find_first_not_of("0123456789.")==version.npos)out.clientVersion=version;
    }
    auto& body=out.body;
    body="{\"context\":{\"client\":{\"clientName\":"+quoteJson(p.name);
    auto field=[&](const char* key,const std::string& value){
        if(!value.empty())body+=",\""+std::string(key)+"\":"+quoteJson(value);
    };
    field("clientVersion",out.clientVersion);
    field("clientScreen","WATCH");
    field("userAgent",p.agent);
    field("browserName",p.browser);
    field("browserVersion",p.browserVersion);
    field("deviceModel",p.model);
    field("osVersion",p.os);
    if(!playback && supportsAccount(client))
        body+=R"(,"tvAppInfo":{"appQuality":"TV_APP_QUALITY_FULL_ANIMATION","zylonLeftNav":true},"webpSupport":false,"animatedWebpSupport":true)";
    body+=R"(,"acceptLanguage":"en","acceptRegion":"US","utcOffsetMinutes":"0")";
    if(visitor.size()<=8192 && visitor.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_-.~%+/=")==visitor.npos){
        out.visitorData=visitor;
        field("visitorData",visitor);
    }
    if(playback && playback->screen.valid()){
        body+=",\"screenWidthPoints\":"+std::to_string(playback->screen.width)+
              ",\"screenHeightPoints\":"+std::to_string(playback->screen.height)+
              ",\"screenPixelDensity\":1,\"screenDensityFloat\":1";
    }
    body+="}}";
    return out;
}
}
bool supportsAccount(Client client){return client==Tv || client==TvDowngraded;}
const char* clientTag(Client client){return client<=Ios?clients[client].tag:"INVALID";}

Request serviceRequest(const std::string& endpoint,const std::string& fields,
                       const std::string& authorization,Client client){
    if(client>Ios || (!authorization.empty() && !supportsAccount(client)))return {};
    auto out=queryBuilder(client,endpoint,{},nullptr);
    out.authorization=authorization;
    if(!fields.empty())out.body+=","+fields;
    out.body+="}";
    return out;
}
Request searchRequest(const std::string& query,Client client,const std::string& params){
    std::string fields="\"query\":"+quoteJson(query);
    if(!params.empty())fields+=",\"params\":"+quoteJson(params);
    return serviceRequest("search",fields,{},client);
}

Request videoInfoRequest(const std::string& id,Client client,const std::string& visitor,
                         const PlaybackContext& playback,const std::string& token){
    if(client>Ios || youtubeWatchUrl(id).empty() || (!token.empty() && !supportsAccount(client)))return {};
    auto out=queryBuilder(client,"player",visitor,&playback);
    if(!token.empty())out.authorization="Bearer "+token;
    auto& body=out.body;
    unsigned stamp=playback.timestamp;
    bool shortStamp=stamp>=10000 && stamp<=99999;
    bool tvStamp=client==Tv && stamp>=10000000 && stamp<=99999999;
    if(shortStamp || tvStamp || playback.screen.valid()){
        body+=R"(,"playbackContext":{"contentPlaybackContext":{"html5Preference":"HTML5_PREF_WANTS","lactMilliseconds":60000)";
        if(shortStamp || tvStamp)body+=",\"signatureTimestamp\":"+std::to_string(stamp);
        body+=R"(},"devicePlaybackCapabilities":{"supportsVp9Encoding":true,"supportXhr":)";
        body+=supportsAccount(client)?"false}}":"true}}";
    }
    if(playback.reel){
        out.url="https://youtubei.googleapis.com/youtubei/v1/reel/reel_item_watch";
        body+=",\"playerRequest\":{";
    }else body+=",";
    body+="\"videoId\":"+quoteJson(id);
    if(!playback.nonce.empty())body+=",\"cpn\":"+quoteJson(playback.nonce);
    if(playback.reel)body+="}";
    if(!playback.playlistId.empty())
        body+=",\"playlistId\":"+quoteJson(playback.playlistId)+",\"playlistIndex\":\"0\"";
    body+="}";
    return out;
}
}
