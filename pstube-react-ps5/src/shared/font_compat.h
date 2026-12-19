#pragma once
namespace smarttube {
// Use a readable equivalent only when the original glyph is missing.
inline unsigned compatibleGlyph(unsigned cp){
    if(cp>=0xff01 && cp<=0xff5e)return cp-0xfee0;
    if(cp==0x3000)return ' ';
    if(cp>=0x1d400 && cp<0x1d6a4){
        auto index=(cp-0x1d400)%52;
        return index<26?'A'+index:'a'+index-26;
    }
    if(cp>=0x1d7ce && cp<=0x1d7ff)return '0'+(cp-0x1d7ce)%10;
    if(cp>=0x24b6 && cp<=0x24cf)return 'A'+cp-0x24b6;
    if(cp>=0x24d0 && cp<=0x24e9)return 'a'+cp-0x24d0;
    return '?';
}
}
