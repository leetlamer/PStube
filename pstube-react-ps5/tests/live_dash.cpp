#include "../experimental/native-decoder/player_response_stream.h"
#include "../experimental/native-decoder/live_dash.h"
#include <cassert>
#include <cstdio>

using namespace pstube_native;
int main(){
    const std::string origin="https://manifest.googlevideo.com/api/manifest/dash/foo";
    const std::string player=R"({"streamingData":{"dashManifestUrl":")"+origin+R"("},"unrelated":{"dashManifestUrl":"invalid"}})";
    PlayerResponseStream parser;
    for(char c:player)assert(parser.append(&c,1)==1);
    assert(parser.finish() && smarttube::playerInfo(parser.root).dash==origin);
    // A combined rendition must not be selected as a separate adaptive video track.
    const std::string card=R"({"itag":308,"mimeType":"video/webm; codecs=\"vp9\"","width":2560,"height":1440,"fps":60,"targetDurationSec":2,"url":"https://r1.googlevideo.com/videoplayback?live=1"})";
    const std::string mixed=R"({"playabilityStatus":{"status":"OK"},"videoDetails":{"videoId":"broadcast","isLive":true},"streamingData":{"formats":[)"+card+"],\"adaptiveFormats\":["+card+"]}}";
    PlayerResponseStream mixedParser;
    for(char c:mixed)assert(mixedParser.append(&c,1)==1);
    assert(mixedParser.finish());
    auto tracks=smarttube::playerInfo(mixedParser.root);
    assert(tracks.streams.size()==2 && !tracks.streams[0].adaptive && tracks.streams[1].adaptive);
    LiveAdaptiveVideo chosen;
    considerLiveAdaptive(chosen,tracks,"agent",1440);
    assert(chosen.quality()==1440 && chosen.vp9 && chosen.fps==60);
    tracks.streams.pop_back();chosen={};
    considerLiveAdaptive(chosen,tracks,"agent",1440);
    assert(chosen.url.empty());
    const std::string prefix=R"(<MPD xmlns="urn:mpeg:dash:schema:mpd:2011" type="dynamic"><Period><AdaptationSet mimeType="video/webm" codecs="vp09.00.51.08" frameRate="60000/1001"><BaseURL>https://r1.googlevideo.com/videoplayback/</BaseURL><SegmentTemplate media="itag/$RepresentationID$/sq/$Number$" initialization="init/$RepresentationID$?a=1&amp;b=2" duration="5000" timescale="1000"/>)";
    const std::string reps=R"(<Representation id="315" width="3840" height="2160"/><Representation id="308" width="2560" height="1440"/>)";
    const std::string end="</AdaptationSet></Period></MPD>";
    LiveDashManifest manifest;LiveAdaptiveVideo t;
    assert(manifest.select(prefix+reps+end,origin,"agent",1440,t) && t.quality()==1440 && t.agent=="agent");
    assert(manifest.select(prefix+reps+end,origin,"agent",2160,t) && t.quality()==2160 && t.fps==60 && t.seconds==5);
    assert(t.dashInit=="https://r1.googlevideo.com/videoplayback/init/315?a=1&b=2");
    assert(dashNumberedUrl(t.dashMedia,"632")=="https://r1.googlevideo.com/videoplayback/itag/315/sq/632");
    LiveAdaptiveVideo vertical;
    assert(manifest.select(prefix+R"(<Representation id="315" width="2160" height="3840"/>)"+end,origin,"agent",2160,vertical));
    assert(vertical.quality()==2160 && vertical.height==3840);
    const std::string hd=R"(<Representation id="303" width="1920" height="1080"/>)";
    t={};t.width=1920;t.height=1080;t.fps=60;t.url="https://r1.googlevideo.com/current";
    assert(manifest.select(prefix+hd+end,origin,"agent",1080,t) && t.vp9 && t.quality()==1080);
    t={};
    assert(manifest.select(prefix+reps+"<ContentProtection/>"+end,origin,"x",2160,t) && !t.quality());
    auto mp4=prefix;
    mp4.replace(mp4.find("video/webm"),10,"video/mp4");
    mp4.replace(mp4.find("vp09.00.51.08"),13,"hvc1.1.6.L153");
    assert(manifest.select(mp4+reps+end,origin,"agent",2160,t) && t.hevc && t.quality()==2160);
    t={};
    const std::string hdr=R"(<SupplementalProperty schemeIdUri="urn:mpeg:mpegB:cicp:TransferCharacteristics" value="16"/>)";
    assert(manifest.select(mp4+reps+hdr+end,origin,"agent",2160,t) && !t.quality());
    assert(!manifest.select("<!DOCTYPE MPD>"+prefix+reps+end,origin,"x",2160,t));
    assert(!manifest.select(prefix+reps,origin,"x",2160,t));
    assert(!manifest.select(prefix+reps+end,"https://unrelated.test/", "x",2160,t));
    assert(dashNumberedUrl("https://r1.googlevideo.com/seg-$Number$.webm","1").empty());
    assert(dashNumberedUrl("https://r1.googlevideo.com/sq/$Number$","1/2").empty());
    smarttube::PlayerInfo info;
    info.live=true;info.status="OK";info.videoId="broadcast";info.dash=origin;
    smarttube::Stream direct;direct.adaptive=true;direct.mime="video/webm; codecs=\"vp9\"";direct.width=2560;
    direct.height=1440;direct.fps=60;direct.url="https://r1.googlevideo.com/videoplayback?live=1";
    info.streams.push_back(direct);
    unsigned requests=0;
    auto fetch=[&](const std::string& url,std::string& document){
        assert(url==origin);++requests;document=prefix+reps+end;return true;
    };
    LiveAdaptiveVideo refreshed;
    assert(refreshDirectLiveVideo(info,"broadcast","agent",2160,refreshed,fetch));
    assert(requests==1 && refreshed.quality()==2160 && !refreshed.dashMedia.empty());
    refreshed={};
    assert(refreshDirectLiveVideo(info,"broadcast","agent",1440,refreshed,fetch));
    assert(requests==1 && refreshed.quality()==1440 && refreshed.dashMedia.empty());
    refreshed={};
    assert(refreshDirectLiveVideo(info,"broadcast","agent",2160,refreshed,[](auto&,auto&){return false;}));
    assert(refreshed.quality()==1440);
    refreshed={};
    assert(!refreshDirectLiveVideo(info,"different","agent",2160,refreshed,fetch));
    info.status="LOGIN_REQUIRED";
    assert(!refreshDirectLiveVideo(info,"broadcast","agent",2160,refreshed,fetch));
    assert(requests==1 && refreshed.url.empty());
    info.status="OK";
    info.streams.front().fps=30;
    assert(refreshDirectLiveVideo(info,"broadcast","agent",1440,refreshed,fetch));
    assert(requests==2 && refreshed.formatId==308 && refreshed.quality()==1440 && refreshed.fps==60);
    assert(preferLiveVideo(refreshed,1440,30,true,1440));
    assert(!preferLiveVideo(refreshed,1440,60,true,1440));
    puts("PASS: player DASH manifest retention, inherited 1440p/2160p formats, signed sequence URLs, initialization, and rejected manifests");
}
