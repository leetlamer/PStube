#include "../experimental/native-decoder/live_input_probe.h"
#include <algorithm>
#include <cassert>
#include <cstring>
#include <fstream>
#include <iterator>
#include <vector>

struct Reader {
    std::vector<uint8_t> bytes;
    size_t cursor=0;
    size_t peekPrefix(uint8_t* buffer,size_t size)const{
        size_t count=std::min(bytes.size()-cursor,size);
        std::copy_n(bytes.begin()+cursor,count,buffer);
        return count;
    }
    static int read(void* opaque,uint8_t* buffer,int size){
        auto& self=*static_cast<Reader*>(opaque);
        size_t count=self.peekPrefix(buffer,size);
        self.cursor+=count;
        return count?int(count):AVERROR_EOF;
    }
};

int main(int argc,char** argv){
    assert(argc==4);
    const char* expected[]={"mov","mpegts","aac"};
    for(int i=1;i<argc;++i){
        std::ifstream file(argv[i],std::ios::binary);
        Reader input{{std::istreambuf_iterator<char>(file),{}}};
        int score=0;
        auto* container=pstube_native::probeLiveInput(input,score);
        assert(container && std::strstr(container->name,expected[i-1]));
        assert(score>AVPROBE_SCORE_RETRY && input.cursor==0);
        AVFormatContext* format=avformat_alloc_context();
        auto* buffer=static_cast<uint8_t*>(av_malloc(65536));
        assert(format && buffer);
        auto* io=avio_alloc_context(buffer,65536,0,&input,Reader::read,nullptr,nullptr);
        assert(io);
        format->pb=io;
        format->flags|=AVFMT_FLAG_CUSTOM_IO;
        assert(avformat_open_input(&format,nullptr,container,nullptr)==0);
        auto* packet=av_packet_alloc();
        assert(packet && av_read_frame(format,packet)==0 && packet->size>0);
        av_packet_free(&packet);
        avformat_close_input(&format);
        av_freep(&io->buffer);
        avio_context_free(&io);
    }
    Reader unknown;
    int score=0;
    assert(!pstube_native::probeLiveInput(unknown,score));
    unknown.bytes.assign(8192,0xa5);
    assert(!pstube_native::probeLiveInput(unknown,score) && unknown.cursor==0);
}
