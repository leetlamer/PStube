#include "../experimental/native-decoder/live_hls_sample.h"
#include "../src/shared/live_hls.h"
#include <cassert>
#include <fstream>
#include <iterator>

int main(int argc,char** argv){
    assert(argc==3);
    {
        using pstube_native::NativeLivePlaylist;
        std::string input="#EXTM3U\r\n#EXT-X-MEDIA-SEQUENCE:500\n#EXT-X-TARGETDURATION:2\n";
        for(unsigned n=0;n<128;++n){
            input+="#EXT-X-MAP:URI=\""+std::string(n<100?"old":"new")+".mp4\"\n";
            input+="#EXTINF:2,\r\n"+std::to_string(n)+".m4s\r\n";
        }
        input+="#EXT-X-ENDLIST";
        for(size_t chunk:{1u,13u,1100u,65536u}){
            NativeLivePlaylist window;
            for(size_t off=0;off<input.size();off+=chunk){
                size_t n=std::min(chunk,input.size()-off);
                assert(window.write(input.data()+off,1,n,&window)==n);
            }
            std::string output,error;smarttube::LiveHlsMediaInfo info;
            assert(window.finish(output) && smarttube::validateLiveHlsMedia(output,"https://example.test/master",error,&info));
            assert(info.ended && info.sequence==612 && info.segments==16);
            assert(info.initialization=="https://example.test/new.mp4" && output.find("old.mp4")==output.npos);
            assert(info.segmentUrls.front()=="https://example.test/112.m4s" && info.segmentUrls.back()=="https://example.test/127.m4s");
        }
        input="#EXTM3U\n#EXT-X-MAP:URI=\"old\"\n#EXTINF:2,\nold.m4s\n#EXT-X-MAP:URI=\"new\"\n#EXTINF:2,\nnew.m4s";
        NativeLivePlaylist changed;std::string output;
        assert(changed.write(input.data(),1,input.size(),&changed)==input.size() && changed.finish(output));
        assert(output.find("old")==output.npos && changed.missedBoundary(1,1) && !changed.missedBoundary(2,1));
    }
    for(int i=1;i<=2;++i){
        std::ifstream file(argv[i],std::ios::binary);
        std::vector<unsigned char> bytes(std::istreambuf_iterator<char>(file),{});
        assert(!bytes.empty());
        const pstube_native::LiveDecoderSample sample{bytes.data(),bytes.size(),
            i==1?2560u:3840u,i==1?1440u:2160u,60u};
        pstube_native::LiveSamplePlaylist fixture;
        auto truncated=sample;truncated.bytes=16;
        assert(!fixture.open(truncated) && fixture.open(sample));
        smarttube::LiveHlsVariant variant;std::string error;
        smarttube::LiveHlsDiagnostics diag;
        assert(smarttube::selectLiveHls(fixture.master(sample.height),fixture.origin,2160,60,variant,error,&diag,"original",true));
        assert(diag.variants==(sample.height==1440?1u:2u));
        assert(variant.url==sample.playlistUrl() && variant.vp9 && variant.fps==sample.fps);
        std::vector<unsigned char> assembled;
        auto append=[](char* data,size_t,size_t n,void* dest){
            auto& out=*static_cast<std::vector<unsigned char>*>(dest);
            out.insert(out.end(),data,data+n);return n;
        };
        for(unsigned first=0;first<4;++first){
            pstube_native::NativeLivePlaylist playlist;
            std::string body;smarttube::LiveHlsMediaInfo parsed;
            assert(fixture.playlist(variant.url,playlist) && playlist.finish(body));
            assert(smarttube::validateLiveHlsMedia(body,variant.url,error,&parsed));
            assert(parsed.sequence==first && parsed.segments==3 && parsed.ended==(first==3));
            if(!first)assert(fixture.transfer(parsed.initialization,append,&assembled));
            for(unsigned j=first?2:0;j<3;++j)assert(fixture.transfer(parsed.segmentUrls[j],append,&assembled));
            assert(!fixture.transfer("https://other.invalid/0.m4s",append,&assembled));
        }
        assert(assembled.size()+8<=bytes.size() && std::equal(assembled.begin(),assembled.end(),bytes.begin()));
        assert(!memcmp(bytes.data()+assembled.size()+4,"mfra",4));
    }
}
