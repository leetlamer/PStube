extern "C" {
#include <libavformat/avformat.h>
#include <libavcodec/avcodec.h>
#include <libswresample/swresample.h>
}
#include <algorithm>
#include <cassert>
#include <cstring>
#include <fstream>
#include <iterator>
#include <memory>
#include <vector>

namespace pstube_native {
using Log=void(*)(const char*,...);
static void quiet(const char*,...){}
struct HttpRangeReader {
    const std::vector<uint8_t>& data;
    size_t cursor=0,bytesRead=0;
    int seekMode=0,seeks=0;
    bool segmented=false,failed=false,cancelled=false,primed=true;
    int attempts=0,failures=0,error=AVERROR(ENOMEM);
    const char* expected="mov";
    bool healthy()const{return !failed;}
    bool isSegmented()const{return segmented;}
    size_t peekPrefix(uint8_t* buf,size_t count)const{
        assert(!segmented && !cursor);
        if(!primed)return 0;
        count=std::min(count,data.size());
        memcpy(buf,data.data(),count);
        return count;
    }
    static int avRead(void* opaque,uint8_t* buf,int bytes){
        auto& r=*static_cast<HttpRangeReader*>(opaque);
        size_t count=std::min(size_t(bytes),r.data.size()-r.cursor);
        if(!count)return AVERROR_EOF;
        memcpy(buf,r.data.data()+r.cursor,count);
        r.cursor+=count;
        r.bytesRead+=count;
        return int(count);
    }
    int64_t seek(int64_t offset,int mode){
        if(cancelled)return AVERROR_EXIT;
        mode&=~AVSEEK_FORCE;
        if(mode==AVSEEK_SIZE)return data.size();
        if(mode==SEEK_CUR)offset+=cursor;
        if(mode==SEEK_END)offset+=data.size();
        if(offset<0 || size_t(offset)>data.size())return AVERROR(EINVAL);
        return cursor=offset;
    }
    static int64_t avSeek(void* opaque,int64_t offset,int mode){
        return static_cast<HttpRangeReader*>(opaque)->seek(offset,mode);
    }
};
static int testOpen(AVFormatContext** ctx,const char* url,const AVInputFormat* input,AVDictionary** opts){
    auto* io=(*ctx)->pb;
    auto& r=*static_cast<HttpRangeReader*>(io->opaque);
    assert(r.cursor==0);
    assert(io->buffer_size==(r.attempts && r.failures?16384:65536));
    if(r.segmented || !r.primed)assert(!input);
    else assert(input && strstr(input->name,r.expected));
    if(++r.attempts<=r.failures){
        r.cursor=1024;
        avformat_free_context(*ctx);
        *ctx=nullptr;
        return r.error;
    }
    return avformat_open_input(ctx,url,input,opts);
}
static int testSeek(AVFormatContext* format,int track,int64_t time,int flags){
    auto& r=*static_cast<HttpRangeReader*>(format->pb->opaque);
    ++r.seeks;
    if(r.seekMode==1)return AVERROR(EINVAL);
    return av_seek_frame(format,track,r.seekMode==2?0:time,flags);
}
}
#define av_seek_frame testSeek
#define avformat_open_input testOpen
#include "../experimental/native-decoder/native_prepared_audio.h"
#undef avformat_open_input
#undef av_seek_frame

using namespace pstube_native;
static std::vector<uint8_t> load(const char* path){
    std::ifstream file(path,std::ios::binary);
    assert(file);
    return {std::istreambuf_iterator<char>(file),{}};
}
static void decode(HttpRangeReader reader,int seconds){
    std::unique_ptr<YouTubeAudioResources> d;
    assert(prepareAudioDecoder(d,reader,quiet));
    assert(reader.attempts==reader.failures+1);
    assert(resumeLongAudio(d,reader,44999999,quiet) && !reader.seeks);
    if(reader.segmented || !d->directMp4)assert(resumeLongAudio(d,reader,600000000,quiet) && !reader.seeks);
    int64_t samples=0;
    int rc;
    assert(d->directMp4==(!reader.segmented && reader.primed && !strcmp(reader.expected,"mov")));
    while((rc=d->readPacket())>=0){
        assert(d->packet->stream_index==d->track);
        assert(avcodec_send_packet(d->codec,d->packet)==0);
        while(avcodec_receive_frame(d->codec,d->frame)==0)samples+=d->frame->nb_samples;
        av_packet_unref(d->packet);
    }
    assert(rc==AVERROR_EOF && samples>=seconds*d->codec->sample_rate);
}
static void reject(HttpRangeReader reader,int attempts){
    std::unique_ptr<YouTubeAudioResources> decoder;
    assert(!prepareAudioDecoder(decoder,reader,quiet));
    assert(reader.attempts==attempts);
}
static void testResume(HttpRangeReader reader,int mode,int64_t startUs=600000000){
    reader.seekMode=mode;
    std::unique_ptr<YouTubeAudioResources> d;
    assert(prepareAudioDecoder(d,reader,quiet));
    assert(resumeLongAudio(d,reader,startUs,quiet));
    assert(reader.seeks==1);
    fprintf(stderr,"AAC resume mode=%d first=%llu bytes=%zu total=%zu opens=%d\n",mode,
            (unsigned long long)d->firstSample,reader.bytesRead,reader.data.size(),reader.attempts);
    if(mode){
        assert(reader.attempts==2 && !d->firstSample && !d->packetReady);
        assert(d->readPacket()==0 && d->packet->pts<=0);
        return;
    }
    const auto target=uint64_t(startUs)*48000/1000000;
    assert(d->packetReady && d->firstSample>=target-20*48000 && d->firstSample<=target-48000);
    assert(reader.bytesRead<reader.data.size()/3);
    const auto firstPts=d->packet->pts;
    assert(d->readPacket()==0 && !d->packetReady && d->packet->pts==firstPts);
    assert(avcodec_send_packet(d->codec,d->packet)==0);
    assert(avcodec_receive_frame(d->codec,d->frame)==0);
    assert(d->frame->pts==firstPts);
    assert(av_rescale_q(firstPts,d->format->streams[d->track]->time_base,AVRational{1,48000})==int64_t(d->firstSample));
    av_packet_unref(d->packet);
    assert(d->readPacket()==0 && d->packet->pts>firstPts);
}
int main(int argc,char** argv){
    assert(argc==5);
    auto indexed=load(argv[3]),dash=load(argv[4]);
    for(int mode:{0,1,2})testResume(HttpRangeReader{indexed},mode);
    testResume(HttpRangeReader{dash},0);
    for(int mode:{1,2})testResume(HttpRangeReader{indexed},mode,59233000);
    for(auto start:{45000000LL,55000000LL,59233000LL,59999999LL,60000000LL,65000000LL,106717000LL,158906000LL,588440000LL}){
        testResume(HttpRangeReader{indexed},0,start);
        testResume(HttpRangeReader{dash},0,start);
    }
    auto mp4=load(argv[1]),webm=load(argv[2]);
    HttpRangeReader opus{webm};
    opus.expected="matroska";
    decode(opus,2);
    opus.primed=false;decode(opus,2);
    HttpRangeReader audio{mp4};
    decode(audio,149);
    audio.failures=1;
    decode(audio,149);
    audio.failures=2;
    reject(audio,2);
    auto other=audio;other.error=AVERROR(EIO);reject(other,1);
    auto bad=audio;bad.failed=true;reject(bad,1);
    auto cancelled=audio;cancelled.cancelled=true;reject(cancelled,1);
    auto segmented=audio;segmented.segmented=true;reject(segmented,1);
    segmented.failures=0;decode(segmented,149);
    audio.failures=0;audio.primed=false;decode(audio,149);
    AudioReadRecovery recovery;
    int64_t pos=42;
    assert(!recovery.take(AVERROR(EIO),false,true,48500000,pos));
    assert(!recovery.take(AVERROR(ENOMEM),true,true,48500000,pos));
    assert(!recovery.take(AVERROR(ENOMEM),false,false,48500000,pos));
    assert(!recovery.take(AVERROR(ENOMEM),false,true,-1,pos));
    assert(pos==42 && recovery.take(AVERROR(ENOMEM),false,true,48500000,pos));
    assert(!recovery.take(AVERROR(ENOMEM),false,true,48540000,pos));
    assert(pos==48500000);
}
