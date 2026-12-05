#include <curl/curl.h>
#include <cassert>
#include <cstdio>
#include <cstring>
#include <string>
CURLcode console_curl_apply_network(CURL*,const void*){return CURLE_OK;}
static const void* retained=nullptr;static size_t retainedSize=0;static unsigned blobs=0,cleared=0;
#undef curl_easy_setopt
static CURLcode captureOption(CURL*,CURLoption option,const void* value){if(option==CURLOPT_CAINFO_BLOB || option==CURLOPT_PROXY_CAINFO_BLOB){auto* blob=static_cast<const curl_blob*>(value);assert(blob && blob->flags==CURL_BLOB_NOCOPY && blob->len>0);retained=blob->data;retainedSize=blob->len;++blobs;}else{assert((option==CURLOPT_CAINFO || option==CURLOPT_CAPATH) && !value);++cleared;}return CURLE_OK;}
#define curl_easy_setopt captureOption
#include "native_tls.h"
int main(){char path[]="/private/tmp/pstube-trust-XXXXXX";int fd=mkstemp(path);assert(fd>=0);FILE* file=fdopen(fd,"wb");const char content[]="-----BEGIN CERTIFICATE-----\nfixture\n-----END CERTIFICATE-----\n";assert(file && fwrite(content,1,strlen(content),file)==strlen(content) && !fclose(file));assert(pstube_native::nativePrimeTrust(path));assert(!remove(path));auto* handle=reinterpret_cast<CURL*>(1);assert(pstube_native::nativeTrust(handle)==CURLE_OK && pstube_native::nativeNetwork(handle)==CURLE_OK);assert(blobs==2 && cleared==2 && retainedSize==strlen(content) && !memcmp(retained,content,retainedSize));assert(pstube_native::nativePrimeTrust("/missing/after/prime"));assert(pstube_native::nativeMediaTrust(handle)==CURLE_OK && blobs==3 && cleared==4 && retainedSize==sizeof(pstube_native::NativeMediaTrustRoots)-1 && retainedSize<25000);puts("PASS: immutable media-only trust subset retained without copying or widening trust");puts("PASS: bounded CA preload survives removed file; origin/proxy blob ownership and obsolete CA path clearing");}
