#include "../experimental/native-decoder/live_adaptive.h"
#include "../src/shared/live_hls.h"
#include "../src/player_features.h"
#include <cassert>
#include "../experimental/native-decoder/live_chroma.h"
#include "../experimental/native-decoder/nv12_preview.h"
#include "../experimental/native-decoder/live_recovery.h"
#include "../experimental/native-decoder/native_transport_layout.h"
int main(){
    using namespace pstube_native;
    unsigned button=1;
    assert(nativeTransportVertical(8,-1,true,button)==3);
    assert(nativeTransportVertical(3,-1,true,button)==NativeTimelineFocus);
    assert(nativeTransportVertical(NativeTimelineFocus,-1,true,button)==NativeTimelineFocus);
    assert(nativeTransportVertical(NativeTimelineFocus,1,true,button)==3);
    assert(nativeTransportVertical(3,-1,false,button)==3);
    using Retry = LiveSegmentRetry;
    for(auto code:{CURLE_SSL_CONNECT_ERROR,CURLE_OUT_OF_MEMORY}){
        assert(canRefreshLiveSegment(code,0,0,false));
        assert(canRefreshLiveSegment(code,302,0,false));
        assert(!canRefreshLiveSegment(code,200,1,false));
        assert(!canRefreshLiveSegment(code,403,0,false));
        assert(!canRefreshLiveSegment(code,0,0,true));
    }
    assert(!canRefreshLiveSegment(CURLE_PEER_FAILED_VERIFICATION,0,0,false));
    assert(!canRefreshLiveSegment(CURLE_HTTP_RETURNED_ERROR,403,0,false));
    assert(liveSegmentRetry(true,true,true,0,true,false,CURLE_PEER_FAILED_VERIFICATION)==Retry::FullTrust);
    assert(liveSegmentRetry(true,true,false,0,true,false,CURLE_PEER_FAILED_VERIFICATION)==Retry::None);
    for(auto code:{CURLE_PEER_FAILED_VERIFICATION,CURLE_OUT_OF_MEMORY}){
        assert(liveSegmentRetry(true,true,true,1,true,false,code)==Retry::None);
        assert(liveSegmentRetry(true,true,true,0,true,true,code)==Retry::None);
        assert(liveSegmentRetry(false,true,true,0,true,false,code)==Retry::None);
        assert(liveSegmentRetry(true,false,true,0,true,false,code)==Retry::None);
        assert(liveSegmentRetry(true,true,true,0,false,false,code)==Retry::None);
    }
    assert(liveSegmentRetry(true,true,true,0,true,false,CURLE_HTTP_RETURNED_ERROR)==Retry::None);
    assert(liveSegmentRetry(true,true,true,0,true,false,CURLE_OUT_OF_MEMORY)==Retry::ReuseConnection);
    LiveAdaptiveVideo direct4k;
    direct4k.width=3840;direct4k.height=2160;direct4k.fps=60;direct4k.vp9=true;
    direct4k.url="https://edge.googlevideo.com/videoplayback?live=1";direct4k.bitrate=16000000;
    assert(direct4k.highRateNumberedVp9() && direct4k.startupReserve()==2000000);
    direct4k.fps=30;assert(!direct4k.highRateNumberedVp9());
    direct4k.fps=60;direct4k.sabr.itag=315;assert(!direct4k.highRateNumberedVp9());
    direct4k.bitrate=1;assert(direct4k.startupReserve()==512*1024);
    direct4k.bitrate=100000000;assert(direct4k.startupReserve()==4*1024*1024);
    for(unsigned width:{1u,15u,16u,17u,1919u,1920u}){
        std::vector<uint8_t> u(width+1),v(width+1),packed(2*width+2,173);
        for(unsigned x=1;x<=width;++x){u[x]=uint8_t(x*31);v[x]=uint8_t(255-x*19);}
        interleaveLiveChroma(packed.data()+1,u.data()+1,v.data()+1,width);
        assert(packed.front()==173 && packed.back()==173);
        for(unsigned x=0;x<width;++x)assert(packed[1+2*x]==u[x+1] && packed[2+2*x]==v[x+1]);
    }
    const std::string origin="https://edge.googlevideo.com";
    assert(liveSequenceUrl(origin+"/videoplayback?foo=1","23")==origin+"/videoplayback?foo=1&sq=23");
    assert(liveSequenceUrl(origin+"/videoplayback/id/xyz?foo=1","23")==origin+"/videoplayback/id/xyz/sq/23?foo=1");
    assert(liveSequenceUrl(origin+"/videoplayback/id/xyz/sq/2","23").empty());
    assert(liveSequenceUrl(origin+"/videoplayback?foo=1","1/2").empty());
    assert(smarttube::channelPhotoUrl("https://yt3.ggpht.com/photo"));
    assert(!smarttube::channelPhotoUrl("https://yt3.ggpht.com.fake.example/photo"));
    std::string master="#EXTM3U\n#EXT-X-MEDIA:TYPE=AUDIO,GROUP-ID=\"main\",URI=\"audio.m3u8\"\n";
    master+="#EXT-X-STREAM-INF:BANDWIDTH=4000000,CODECS=\"avc1.640028,mp4a.40.2\",RESOLUTION=1920x1080\nlow.m3u8\n";
    master+="#EXT-X-STREAM-INF:BANDWIDTH=22000000,CODECS=\"vp09.00.51.08\",AUDIO=\"main\",RESOLUTION=3840x2160,FRAME-RATE=60\nhigh.m3u8\n";
    smarttube::LiveHlsVariant best;std::string error;
    assert(smarttube::selectLiveHls(master,origin+"/master.m3u8",2160,60,best,error,nullptr,"original",true));
    assert(best.height==2160 && best.vp9 && best.audioUrl==origin+"/audio.m3u8");
    assert(smarttube::selectLiveHls(master,origin+"/master.m3u8",livePlaylistLimit(2160),60,best,error,nullptr,"original",true));
    assert(best.height==1080);

    const std::string first="#EXTM3U\n";
    const std::string base=origin+"/live/events/master.m3u8?old=1";
    const std::string low="#EXT-X-STREAM-INF:BANDWIDTH=4000000,CODECS=\"avc1.640028,mp4a.40.2\",RESOLUTION=1920x1080\n?route=low\n";
    const std::string audio="#EXT-X-MEDIA:TYPE=AUDIO,GROUP-ID=\"main\",URI=\"../audio/live.m3u8?sig=x:y..z\"\n";
    const std::string high="#EXT-X-STREAM-INF:BANDWIDTH=8000000,CODECS=\"vp09.00.51.08\",AUDIO=\"main\",RESOLUTION=2560x1440";
    smarttube::LiveHlsDiagnostics diagnostic;
    auto select=[&](const std::string& variants){
        return smarttube::selectLiveHls(first+audio+low+variants,base,2160,60,best,error,&diagnostic,"original",true);
    };
    assert(select("") && diagnostic.highestListedEdge==1080 && diagnostic.highestListedResult=="accepted");
    assert(best.url==origin+"/live/events/master.m3u8?route=low");
    const std::string hdr=high+",VIDEO-RANGE=PQ\nhdr.m3u8\n";
    assert(select(hdr) && best.height==1080 && diagnostic.highestListedEdge==1440 && diagnostic.highestListedResult=="HDR");
    const std::string sdr=high+"\n../vp9/./1440.m3u8?sig=a:b..c\n";
    for(const auto& variants:{sdr+hdr,hdr+sdr}){
        assert(select(variants) && diagnostic.highestListedResult=="accepted" && best.height==1440);
        assert(best.url==origin+"/live/vp9/1440.m3u8?sig=a:b..c" && best.audioUrl==origin+"/live/audio/live.m3u8?sig=x:y..z");
    }
    for(const auto& invalid:{"../../../escape","http://other.test/path","//other.test/path"}){
        assert(select(high+"\n"+invalid+"\n") && best.height==1080 && diagnostic.highestListedResult=="url");
    }
    auto portraitMaster=first;
    for(unsigned edge:{1440u,2160u}){
        unsigned height=edge==1440?2560:3840;
        std::string dimensions=std::to_string(edge)+"x"+std::to_string(height);
        portraitMaster+="#EXT-X-STREAM-INF:BANDWIDTH=8000000,CODECS=\"vp09.00.51.08,mp4a.40.2\",RESOLUTION="+dimensions+"\n"+dimensions+".m3u8\n";
        std::vector<uint8_t> pixels(size_t(edge)*height*3/2,128);
        std::vector<uint32_t> screen(192*108);
        for(auto render:{previewNv12,previewNv12Filtered}){
            assert(render(pixels.data(),pixels.size(),edge,height,edge,screen.data(),screen.size(),192,108,0,0));
            assert(screen[54*192]==0xff000000 && screen[54*192+96]==previewRgb(128,128,128));
            assert(!render(pixels.data(),pixels.size()-1,edge,height,edge,screen.data(),screen.size(),192,108,0,0));
        }
    }
    for(unsigned edge:{1440u,2160u}){
        assert(smarttube::selectLiveHls(portraitMaster,origin+"/master",edge,60,best,error,nullptr,"original",true));
        assert(best.width==edge && best.height==(edge==1440?2560u:3840u));
    }
    assert(!smarttube::selectLiveHls(portraitMaster,origin+"/master",1080,60,best,error,nullptr,"original",true));
    assert(!smarttube::fitsUhd420(3840,3840) && !smarttube::fitsUhd420(2160,3842) && !smarttube::fitsUhd420(1439,2560));
    static_assert((592+32)*(1280+32)<640*1280);
    static_assert(smarttube::liveDecoderPixelLimit(592,1280)>=640*1280);
    static_assert(smarttube::liveDecoderPixelLimit(3840,2160)>=3840*2176);
    static_assert(smarttube::liveDecoderPixelLimit(2160,3840)>=2176*3840);
    static_assert(smarttube::liveDecoderPixelLimit(3840,3840)==0);
    const std::string avc="#EXT-X-STREAM-INF:BANDWIDTH=5000000,CODECS=\"avc1.640028,mp4a.40.2\",RESOLUTION=1920x1080,FRAME-RATE=59.94\na.m3u8\n";
    const std::string vp9="#EXT-X-STREAM-INF:BANDWIDTH=4000000,CODECS=\"vp09.00.51.08,mp4a.40.2\",RESOLUTION=1920x1080,FRAME-RATE=59.94\nv.m3u8\n";
    std::vector<smarttube::LiveHlsVariant> formats;
    assert(smarttube::selectLiveHls(first+avc+vp9,base,2160,60,best,error,nullptr,"original",true,&formats));
    assert(formats.size()==2 && formats[0].url!=formats[1].url && formats[0].vp9!=formats[1].vp9);
    VideoFormatMenu menu;
    VideoFormat avcFormat{VideoDelivery::Playlist,1920,1080,59940,5000000,0,"AVC"};
    VideoFormat vp9Format{VideoDelivery::Playlist,1920,1080,59940,4000000,0,"VP9"};
    VideoFormat portrait{VideoDelivery::Segments,1440,2560,60000,9020000,0,"VP9"};
    for(const auto& row:{avcFormat,portrait,vp9Format,portrait})menu.add(row);
    assert(menu.rows.size()==3 && menu.rows.front()==portrait);
    assert(avcFormat.label()=="1080p  AVC  59.94 fps  5.00 Mbps");
    assert(portrait.label()=="1440p  VP9  60 fps  9.02 Mbps");
    menu.choice=vp9Format;menu.playing=avcFormat;menu.fallback("Unavailable");
    assert(menu.choice.automatic() && menu.playing==avcFormat && menu.notice=="Unavailable");
    VideoFormatMenu crowded;
    for(unsigned i=1;i<=96;++i){auto row=avcFormat;row.bitrate=i;crowded.add(row);}
    auto uhd=portrait;uhd.width=3840;uhd.height=2160;
    crowded.add(uhd);
    assert(crowded.rows.size()==96 && crowded.rows.front()==uhd && uhd.label().find("4K")!=std::string::npos);
    crowded.markSegmentRefused(uhd);crowded.markSegmentRefused(uhd);
    assert(crowded.refusedSegments.size()==1 && crowded.segmentRefused(uhd) && !crowded.segmentRefused(avcFormat));
    menu.setVerification(vp9Format,2);
    assert(menu.playingFallback());
    assert(!menu.selectRequiresRestart(avcFormat) && menu.choice==avcFormat);
    assert(!menu.selectRequiresRestart(avcFormat) && !menu.playingFallback());
    assert(menu.selectRequiresRestart(vp9Format));
    assert(menu.selectRequiresRestart({}) && menu.playingFallback());
    menu.playing=vp9Format;
    assert(!menu.playingFallback());
    for(const auto& variants:{avc+vp9,vp9+avc}){
        assert(smarttube::selectLiveHls(first+variants,origin+"/m.m3u8",1080,60,best,error,nullptr,"original",true));
        assert(best.vp9 && best.url==origin+"/v.m3u8");
    }

    smarttube::LiveHlsVariant current;
    assert(smarttube::selectLiveHls(first+avc,origin+"/a",1080,60,current,error,nullptr,"original",true));
    auto opus=vp9;
    opus.replace(opus.find("mp4a.40.2"),9,"opus");
    assert(smarttube::selectLiveHls(first+opus,origin+"/v",1080,60,best,error,nullptr,"original",true));
    assert(smarttube::preferLiveHlsVariant(best,current) && !smarttube::preferLiveHlsVariant(current,best));
    best.frameRate=30;assert(!smarttube::preferLiveHlsVariant(best,current));
    assert(!smarttube::selectLiveHls(first+opus,origin+"/v",1080,60,best,error,nullptr,"original",false));

    LiveSegmentHeader header;
    auto field=[&](std::string line){assert(LiveSegmentHeader::read(line.data(),1,line.size(),&header)==line.size());};
    field("X-Head-Seqnum: 999\r\n");assert(header.number.empty());
    field("x-SEQUENCE-num: 123\r\n");assert(header.number=="123" && !header.invalid);
    field("X-Sequence-Num: 124\r\n");assert(header.invalid);
    field("HTTP/2 200\r\n");assert(!header.invalid && header.number.empty());
    field("X-Sequence-Num: 1/2\r\n");assert(header.invalid);
    assert(keepLiveStreamForLimit(2160,1440,1080,1440));
    assert(keepLiveStreamForLimit(2160,1080,1080,2160));
    assert(keepLiveStreamForLimit(2160,1440,1080,2160));
    assert(keepLiveStreamForLimit(1440,2160,1080,2160));
    assert(!keepLiveStreamForLimit(1440,2160,1440,0));
    assert(!keepLiveStreamForLimit(2160,1440,2160,0));
    assert(!keepLiveStreamForLimit(1440,2160,1080,1440));
}
