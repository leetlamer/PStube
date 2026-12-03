#define PSTUBE_NATIVE_HTTPS
#define main httpUnitMain
#include "http_stream_test.cpp"
#undef main
int main(){uint8_t data[65536];uLong crc=crc32(0,Z_NULL,0);for(size_t at=0;at<6291456;at+=sizeof(data)){for(size_t i=0;i<sizeof(data);++i)data[i]=(at+i)%251;crc=crc32(crc,data,sizeof(data));}
 for(unsigned bad=0;bad<2;++bad){HttpStream stream(log,timer);stream.configurePlainIntegrity(6291456,static_cast<uint32_t>(crc)^bad);assert(stream.start("http://mock/fixture"));int n;while((n=stream.read(data,sizeof(data)))>0){}assert(n==AVERROR_EOF);assert(stream.finish(false)==!bad);}
 puts("PASS: bounded plain HTTP input integrity accepts exact bytes and rejects incorrect delivered CRC");return 0;}
