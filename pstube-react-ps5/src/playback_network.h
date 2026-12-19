#pragma once
#include <atomic>
#include <cstddef>
#include <curl/curl.h>

namespace playbackNetwork {
enum Mode { Standard, Http2, Compatibility, Count };
inline std::atomic<int> active{Standard};
inline bool valid(int mode) { return mode>=Standard && mode<Count; }
inline const char* label(int mode) {
    switch(mode) {
        case Http2: return "HTTP/2 preferred (experimental)";
        case Compatibility: return "Compatibility (smaller 4K requests)";
        default: return "Standard (HTTP/1.1)";
    }
}
inline size_t window(unsigned height,int mode) {
    if(height>1440) return (mode==Compatibility ? 2u : 4u)*1024*1024;
    return height>1080 ? 1024u*1024 : 512u*1024;
}
inline bool protocolError(CURLcode rc) {
    return rc==CURLE_HTTP2 || rc==CURLE_HTTP2_STREAM;
}
inline long version(int mode,bool fallback) {
    return mode==Http2 && !fallback ? CURL_HTTP_VERSION_2TLS : CURL_HTTP_VERSION_1_1;
}
}
