#pragma once
extern "C" {
#include <libavformat/avformat.h>
}

namespace pstube_native {
// FFmpeg normally copies the probe into a growable buffer and then resizes
// it to the AVIO buffer size to rewind. The live ring already holds those bytes.
template<class Input>
const AVInputFormat* probeLiveInput(Input& input,int& score){
    constexpr size_t prefixSize=8192;
    uint8_t bytes[prefixSize+AVPROBE_PADDING_SIZE]{};
    const size_t count=input.peekPrefix(bytes,prefixSize);
    if(!count)return nullptr;
    AVProbeData probe{};
    probe.filename="";
    probe.buf=bytes;
    probe.buf_size=static_cast<int>(count);
    score=AVPROBE_SCORE_RETRY;
    return av_probe_input_format2(&probe,1,&score);
}
}
