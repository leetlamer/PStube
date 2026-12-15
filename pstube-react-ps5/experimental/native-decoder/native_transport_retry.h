#pragma once
#include <curl/curl.h>
#include <stdint.h>
#include <string>
namespace pstube_native {
struct NativeStreamWrite {curl_write_callback callback;void* context;size_t accepted=0;static size_t write(char* bytes,size_t size,size_t count,void* opaque){auto& self=*static_cast<NativeStreamWrite*>(opaque);if(size && count>SIZE_MAX/size)return 0;size_t used=self.callback(bytes,size,count,self.context);self.accepted+=used;return used;}};
inline bool nativeGoogleMediaOrigin(const std::string& url){
    if(url.rfind("https://",0))return false;
    auto end=url.find('/',8);if(end==std::string::npos)return false;
    auto host=url.substr(8,end-8);
    if(host.size()>4 && host.compare(host.size()-4,4,":443")==0)host.resize(host.size()-4);
    return host.size()>16 && host.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.-")==std::string::npos &&
        host.compare(host.size()-16,16,".googlevideo.com")==0;
}
enum class LiveSegmentRetry { None, ReuseConnection, FullTrust };
inline LiveSegmentRetry liveSegmentRetry(bool mediaGet, bool streamed, bool limitedTrust,
                                         size_t accepted, bool emptyBody, bool cancelled, CURLcode code) {
    if (!mediaGet || !streamed || accepted || !emptyBody || cancelled) return LiveSegmentRetry::None;
    if (code == CURLE_OUT_OF_MEMORY) return LiveSegmentRetry::ReuseConnection;
    if (code == CURLE_PEER_FAILED_VERIFICATION && limitedTrust) return LiveSegmentRetry::FullTrust;
    return LiveSegmentRetry::None;
}
// A playlist reload may provide a fresh URL for the same segment. A partial
// segment has already entered the demuxer and must never be replayed in place.
inline bool canRefreshLiveSegment(CURLcode code,long status,size_t accepted,bool cancelled){
    if(cancelled || accepted || status>=400)return false;
    return code==CURLE_SSL_CONNECT_ERROR || code==CURLE_OUT_OF_MEMORY ||
           code==CURLE_COULDNT_CONNECT || code==CURLE_RECV_ERROR ||
           code==CURLE_GOT_NOTHING || code==CURLE_OPERATION_TIMEDOUT;
}
// Only a failure before the player service responds can consume the recovery attempt.
inline bool retryLiveInventory(CURLcode code,long status,size_t received,long verify,bool cancelled){
    if(cancelled || status!=0 || received)return false;
    // libcurl may report a nonzero verification result when allocation fails before a response.
    // A retry starts another fully verified request and never accepts data from the failed one.
    if(code==CURLE_OUT_OF_MEMORY)return true;
    if(verify!=0)return false;
    return code==CURLE_SSL_CONNECT_ERROR || code==CURLE_COULDNT_RESOLVE_HOST ||
        code==CURLE_COULDNT_CONNECT || code==CURLE_OPERATION_TIMEDOUT || code==CURLE_GOT_NOTHING ||
        code==CURLE_RECV_ERROR || code==CURLE_SEND_ERROR;
}
inline bool nativeRetryMediaGet(bool get,bool media,size_t accepted,bool empty,CURLcode code,bool cancelled){return get && media && !accepted && empty && !cancelled && (code==CURLE_SSL_CONNECT_ERROR || code==CURLE_SSL_CACERT_BADFILE || code==CURLE_GOT_NOTHING);}
}
