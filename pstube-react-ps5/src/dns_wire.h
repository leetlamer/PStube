#pragma once
#include <stddef.h>
#include <stdint.h>
#include <string.h>
/* Bounded RFC8484 A-query framing. No system DNS writes or silent fallback. */
static inline unsigned pstube_dns_u16(const unsigned char* p){return ((unsigned)p[0]<<8)|p[1];}
static inline uint32_t pstube_dns_u32(const unsigned char* p){return ((uint32_t)p[0]<<24)|((uint32_t)p[1]<<16)|((uint32_t)p[2]<<8)|p[3];}
static inline size_t pstube_dns_query(const char* host,unsigned char* out,size_t capacity){
    if(!host || !out || capacity<18)return 0;size_t length=strlen(host);if(!length || length>253)return 0;memset(out,0,12);out[2]=1;out[5]=1;size_t at=12,start=0;
    for(size_t i=0;i<=length;++i){unsigned char c=(unsigned char)host[i];if(c=='.' || !c){size_t count=i-start;if(!count || count>63 || at+count+6>capacity)return 0;out[at++]=(unsigned char)count;memcpy(out+at,host+start,count);at+=count;start=i+1;if(c && i+1==length)break;}else if(!((c>='a' && c<='z') || (c>='A' && c<='Z') || (c>='0' && c<='9') || c=='-'))return 0;}
    out[at++]=0;out[at++]=0;out[at++]=1;out[at++]=0;out[at++]=1;return at;
}
static inline int pstube_dns_skip_name(const unsigned char* bytes,size_t count,size_t* offset){size_t at=*offset,consumed=0;int jumped=0;for(unsigned step=0;step<128;++step){if(at>=count)return 0;unsigned len=bytes[at];if((len&192)==192){if(at+1>=count)return 0;size_t target=((size_t)(len&63)<<8)|bytes[at+1];if(target>=at)return 0;if(!jumped)consumed=at+2;jumped=1;at=target;}else{if(len&192 || len>63 || at+1+len>count)return 0;at+=1+len;if(!len){*offset=jumped?consumed:at;return 1;}}}return 0;}
static inline int pstube_dns_answer(const unsigned char* bytes,size_t count,const unsigned char* query,size_t querySize,unsigned char address[4],uint32_t* ttl){
    if(!bytes || !query || !address || !ttl || count<12 || querySize<17 || querySize>count || bytes[0]!=query[0] || bytes[1]!=query[1] || (bytes[2]&0xfa)!=0x80 || (bytes[3]&15) || pstube_dns_u16(bytes+4)!=1 || memcmp(bytes+12,query+12,querySize-12))return 0;
    unsigned answers=pstube_dns_u16(bytes+6);if(!answers || answers>64)return 0;uint32_t chainTtl=UINT32_MAX;size_t at=querySize;for(unsigned i=0;i<answers;++i){if(!pstube_dns_skip_name(bytes,count,&at) || at+10>count)return 0;unsigned type=pstube_dns_u16(bytes+at),cls=pstube_dns_u16(bytes+at+2),length=pstube_dns_u16(bytes+at+8);uint32_t life=pstube_dns_u32(bytes+at+4);at+=10;if(length>count-at)return 0;if(type==5 && cls==1 && life<chainTtl)chainTtl=life;if(type==1 && cls==1 && length==4){memcpy(address,bytes+at,4);*ttl=life<chainTtl?life:chainTtl;return 1;}at+=length;}return 0;
}
