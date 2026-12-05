#pragma once
#include <curl/curl.h>
#include <stdint.h>
#include <string>
namespace pstube_native {
struct NativeStreamWrite {curl_write_callback callback;void* context;size_t accepted=0;static size_t write(char* bytes,size_t size,size_t count,void* opaque){auto& self=*static_cast<NativeStreamWrite*>(opaque);if(size && count>SIZE_MAX/size)return 0;size_t used=self.callback(bytes,size,count,self.context);self.accepted+=used;return used;}};
inline bool nativeGoogleMediaOrigin(const std::string& url){if(url.rfind("https://",0))return false;auto end=url.find('/',8);if(end==std::string::npos)return false;auto host=url.substr(8,end-8);return host.size()>16 && host.find_first_of("@:#") == std::string::npos && host.compare(host.size()-16,16,".googlevideo.com")==0;}
inline bool nativeRetryMediaGet(bool get,bool media,size_t accepted,bool empty,CURLcode code,bool cancelled){return get && media && !accepted && empty && !cancelled && (code==CURLE_SSL_CONNECT_ERROR || code==CURLE_SSL_CACERT_BADFILE || code==CURLE_GOT_NOTHING);}
}
