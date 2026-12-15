#include "../experimental/native-decoder/live_playlist_window.h"
#include "../experimental/native-decoder/player_response_stream.h"
#include "../experimental/native-decoder/live_adaptive.h"
#include <cassert>
#include "../experimental/native-decoder/live_timeline.h"

int main(){
    smarttube::Json replay;std::string replayError;
    assert(smarttube::parseJson(R"({"playabilityStatus":{"status":"OK","reason":"This live event has ended."},"videoDetails":{"isLive":false}})",replay,replayError));
    assert(smarttube::playerInfo(replay).broadcast==smarttube::BroadcastState::Ended);
    using namespace pstube_native;
    std::string playlist="#EXTM3U\n#EXT-X-TARGETDURATION:5\n#EXT-X-MEDIA-SEQUENCE:800\n";
    for(int i=0;i<30;++i)playlist+="#EXTINF:5,\nseg"+std::to_string(i)+"\n";
    NativeLivePlaylist window;
    auto read=[&](std::string chunk){
        for(auto& byte:chunk)assert(window.write(&byte,1,1,&window)==1);
    };
    read(playlist);
    read("#EXT-X-DISCONTINUITY\n#EXTINF:5,\nnew.ts\n");
    std::string result;assert(window.finish(result));
    assert(result.find("#EXT-X-MEDIA-SEQUENCE:830\n")!=std::string::npos);
    assert(window.missedBoundary(829,830) && window.missedBoundary(830,830));
    assert(!window.missedBoundary(831,830));
    // Curl can split a CRLF or a long URI anywhere, including at the line limit.
    std::string large="#EXTM3U\r\n#EXT-X-TARGETDURATION:2\r\n";
    for(unsigned n=0;n<480;++n)large+="#EXTINF:2,\r\n"+std::string(1200,'a')+std::to_string(n)+"\r\n";
    large+="#EXT-X-ENDLIST";
    std::string expected;
    for(size_t step:{size_t(16384),size_t(47),size_t(1),large.size()}){
        NativeLivePlaylist reader;
        for(size_t pos=0;pos<large.size();pos+=step){
            size_t length=std::min(step,large.size()-pos);
            assert(reader.write(large.data()+pos,1,length,&reader)==length);
        }
        std::string output;
        assert(reader.wireBytes()==large.size() && reader.finish(output));
        assert(output.find("#EXT-X-MEDIA-SEQUENCE:464\n")!=std::string::npos);
        if(expected.empty())expected=output;else assert(output==expected);
    }
    for(size_t extra:{0u,1u}){
        NativeLivePlaylist reader;
        std::string uri(16384,'a');
        std::string head="#EXTM3U\n#EXTINF:2,\n";
        assert(reader.write(head.data(),1,head.size(),&reader)==head.size());
        assert(reader.write(uri.data(),1,uri.size(),&reader)==uri.size());
        std::string end=extra?"a\n":"\n";
        assert(reader.write(end.data(),1,end.size(),&reader)==(extra?0:end.size()));
        assert(reader.finish(result)==!extra);
    }
    assert(liveReloadIntervalMs(5,true)==5000 && liveReloadIntervalMs(5,false)==2500);
    assert(liveReloadIntervalMs(2,true)==2000 && liveReloadIntervalMs(2,false)==1000);
    assert(liveFrameStepUs(60000,1001,30)==16683);
    assert(liveFrameStepUs(24000,1001,60)==41708);
    assert(liveFrameStepUs(0,0,60)==16667 && liveFrameStepUs(0,0,0)==33367);
    LiveAdaptiveVideo route;
    assert(!liveHasTargetRoute(1080,route,2160));
    route.width=3840;route.height=2160;
    assert(!liveHasTargetRoute(1080,route,2160));
    route.url="https://example.test/media";route.sabr.itag=313;
    assert(!liveHasTargetRoute(1080,route,2160));
    route.sabr.itag=0;
    assert(liveHasTargetRoute(1080,route,2160) && liveHasTargetRoute(2160,{},2160));
    LiveRecovery recovery;
    assert(!recovery.retry(false,0,0) && !recovery.retry(true,1,0));
    assert(recovery.retry(true,0,0) && recovery.retry(true,0,1000000));
    assert(!recovery.retry(true,0,0) && recovery.retry(true,0,31000000));

    std::string doc=R"({"playabilityStatus":{"status":"OK"},"videoDetails":{"videoId":"abcdefghijk"},"microformat":{"playerMicroformatRenderer":{"liveBroadcastDetails":{"isLiveNow":true}}},"streamingData":{"adaptiveFormats":[{"itag":99,"mimeType":"video/mp4; codecs=\"hvc1.1.6.L153.B0\"","width":3840,"height":2160,"fps":60,"url":"https://cdn.googlevideo.com/videoplayback?source=yt_live_broadcast&n=issued"}]}})";
    smarttube::PlayerInfo denied;
    denied.status="UNPLAYABLE";denied.reason="The page needs to be reloaded.";
    assert(smarttube::playerRequestsReload(denied));
    denied.errorDetail="Sign in to confirm your age";
    assert(!smarttube::playerRequestsReload(denied));
    denied.status="LOGIN_REQUIRED";denied.reason="Sign in to confirm you're not a bot";
    assert(!smarttube::playerRequestsReload(denied));
    PlayerResponseStream response;
    assert(response.append(doc.data(),doc.size())==doc.size() && response.finish());
    auto info=smarttube::playerInfo(response.root);assert(info.live && response.offeredVideoEdge==2160);
    LiveAdaptiveVideo video;considerLiveAdaptive(video,info,"test",2160);
    assert(video.quality()==2160 && video.hevc && video.seconds==0);
    assert(liveSequenceUrl(video.url,"123")==info.streams.front().url+"&sq=123");
    info.streams.front().cipher="unavailable";video={};
    considerLiveAdaptive(video,info,"test",2160);assert(video.url.empty());

    auto parse=[](const std::string& body){
        PlayerResponseStream parser;
        for(char ch:body)assert(parser.append(&ch,1)==1);
        assert(parser.finish());return smarttube::playerInfo(parser.root);
    };
    auto file=parse(R"({"streamingData":{"adaptiveFormats":[{"itag":999,"mimeType":"video/mp4; codecs=\"vp09.00.51.08\"","width":1920,"height":1080,"url":"https://example.test/video","contentLength":"987654"}]}})");
    assert(file.streams.size()==1 && file.streams[0].adaptive && file.streams[0].url=="https://example.test/video");
    auto marked=doc;
    marked.replace(marked.find("source=yt_live_broadcast"),24,"live=1");
    auto live=parse(marked);video={};considerLiveAdaptive(video,live,"test",2160);assert(video.quality()==2160);
    assert(!liveUrlMarker("https://host/videoplayback?live=10"));
    auto dvr=doc;
    dvr.replace(dvr.find("source=yt_live_broadcast"),24,"id=abc");
    auto ordinary=parse(dvr);video={};considerLiveAdaptive(video,ordinary,"test",2160);assert(!video.quality());
    dvr.insert(dvr.find("\"itag\""),R"("maxDvrDurationSec":14400,)");
    auto timed=parse(dvr);considerLiveAdaptive(video,timed,"test",2160);assert(video.quality()==2160);
    for(const std::string value:{"\"14400\"","\"0\"","\"+2\"","true","\"12abc\""}){
        std::string offered=dvr;
        offered.replace(offered.find("14400"),5,value);
        auto formats=parse(offered);video={};
        considerLiveAdaptive(video,formats,"test",2160);
        assert((video.quality()>0)==(value=="\"14400\""));
    }
    auto duration=dvr;duration.replace(duration.find("\"maxDvrDurationSec\":14400"),std::string(R"("maxDvrDurationSec":14400)").size(),R"("targetDurationSec":"5")");
    auto chunked=parse(duration);video={};considerLiveAdaptive(video,chunked,"test",2160);assert(video.seconds==5);
    using smarttube::BroadcastState;
    assert(parse(R"({"playabilityStatus":{"status":"LIVE_STREAM_OFFLINE","liveStreamability":{"liveStreamabilityRenderer":{"offlineSlate":{"liveStreamOfflineSlateRenderer":{"scheduledStartTime":"2030000000"}}}}}})").broadcast==BroadcastState::Upcoming);
    assert(parse(R"({"playabilityStatus":{"status":"UNPLAYABLE","reason":"This live event has ended."}})").broadcast==BroadcastState::Ended);
    assert(parse(R"({"playabilityStatus":{"status":"LIVE_STREAM_OFFLINE"}})").broadcast==BroadcastState::Unknown);
    assert(parse(R"({"playabilityStatus":{"status":"OK"},"microformat":{"playerMicroformatRenderer":{"liveBroadcastDetails":{"endTimestamp":"yesterday"}}}})").broadcast==BroadcastState::Unknown);
    smarttube::Json cards;std::string error;
    assert(smarttube::parseJson(R"({"items":[{"videoId":"scheduled","title":"Launch","upcomingEventData":{"startTime":"2030000000"}},{"videoId":"live","title":"Upcoming news","thumbnailOverlays":[{"thumbnailOverlayTimeStatusRenderer":{"style":"LIVE"}}]}]})",cards,error));
    auto listed=smarttube::catalog(cards);assert(listed.size()==2 && listed[0].badge=="UPCOMING" && listed[1].badge=="LIVE");
    assert(smarttube::parseJson(R"({"items":[{"videoId":"abcdefghijk","title":"First","navigationEndpoint":{"watchEndpoint":{"videoId":"abcdefghijk","playlistId":"PLabc-123"}}},{"videoId":"differentID","title":"Other","navigationEndpoint":{"watchEndpoint":{"videoId":"abcdefghijk","playlistId":"PLwrong"}}}]})",cards,error));
    listed=smarttube::catalog(cards);
    assert(listed.size()==2 && listed[0].playbackPlaylistId=="PLabc-123" && listed[1].playbackPlaylistId.empty());

}
