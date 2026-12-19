#include "../experimental/native-decoder/vod_adaptation.h"
#include "../experimental/native-decoder/video_formats.h"
#include <cassert>
using namespace pstube_native;
struct Track {VideoFormat format;std::string url;uint64_t bytes;bool hdr=false;};
struct Source {
    bool hdr10=false;
    int height=2160;
    uint64_t videoBytes=4270121915;
    std::vector<Track> fileTracks;
};
int main(){
    Source movie;
    constexpr int64_t duration=1424816000;
    auto demand=averageVideoRate(movie.videoBytes,duration);
    assert(demand>23900000 && demand<24000000);
    DeliveryTrend trend;
    auto sample=[](unsigned seq,unsigned us=4198874){return deliverySample(seq,4194304,us);};
    auto observe=[&](uint64_t s,int64_t ahead){return trend.observe(s,demand,ahead,30000000,60000000,false);};
    assert(!observe(sample(1),15000000));
    assert(!observe(sample(1),2000000));
    assert(!observe(sample(2),12000000));
    assert(!observe(sample(3,400000),5000000));
    assert(!observe(sample(4),15000000));
    assert(!observe(sample(5),12000000));
    assert(!observe(sample(6),9000000));
    auto rate=observe(sample(6),7000000);
    assert(rate>7900000 && rate<8100000);
    assert(!trend.observe(sample(7),demand,1000000,30000000,1000000,true));
    assert(!trend.observe(sample(8),demand,1000000,1000000,30000000,true));
    DeliveryTrend stable;
    for(int i=1;i<12;++i)assert(!stable.observe(sample(i),demand,5000000,30000000,60000000,false));
    movie.fileTracks={
        {{VideoDelivery::File,2560,1440,60000,14500000,308,"VP9"},"1440",2400000000},
        {{VideoDelivery::File,1920,1080,60000,7000000,303,"VP9"},"1080",1000000000},
        {{VideoDelivery::File,1280,720,60000,3800000,302,"VP9"},"720",560000000},
        {{VideoDelivery::File,2560,1440,60000,5000000,999,"VP9"},"expired",600000000},
        {{VideoDelivery::File,2560,1440,60000,5000000,998,"VP9"},"hdr",600000000,true}};
    auto expired=[](const auto& url){return url=="expired";};
    VodAdaptation autoMode;
    assert(autoMode.propose(movie,rate,duration,expired) && autoMode.pending==303);
    assert(autoMode.propose(movie,2000000,duration,expired) && autoMode.pending==302);
    movie.hdr10=true;
    assert(!autoMode.propose(movie,rate,duration,expired));
    autoMode.switchedAt=12000000;
    assert(!autoMode.ready(56000000) && autoMode.ready(57000000));
    autoMode.reset();
    assert(!autoMode.pending && !autoMode.selected);
}
