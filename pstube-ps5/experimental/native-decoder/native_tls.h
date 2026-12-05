#pragma once
#include <cstdio>
#include "media_trust_roots.h"
#include <pthread.h>
namespace pstube_native {
#ifndef PSTUBE_HTTP_HOST
inline unsigned char nativeCaBytes[512*1024];inline size_t nativeCaSize=0;inline pthread_mutex_t nativeCaLock=PTHREAD_MUTEX_INITIALIZER;
inline bool nativePrimeTrust(const char* path="/app0/fixtures/pstube-ca.pem"){
    pthread_mutex_lock(&nativeCaLock);if(nativeCaSize){pthread_mutex_unlock(&nativeCaLock);return true;}FILE* file=fopen(path,"rb");bool ok=false;
    if(file){size_t n=fread(nativeCaBytes,1,sizeof(nativeCaBytes),file);ok=n>0 && n<sizeof(nativeCaBytes) && !ferror(file) && feof(file);fclose(file);if(ok)nativeCaSize=n;}
    pthread_mutex_unlock(&nativeCaLock);return ok;
}
inline CURLcode nativeTrustBlob(CURL* curl,CURLoption option){if(!nativePrimeTrust())return CURLE_SSL_CACERT_BADFILE;curl_blob blob{nativeCaBytes,nativeCaSize,CURL_BLOB_NOCOPY};return curl_easy_setopt(curl,option,&blob);}
#endif
inline CURLcode nativeNetwork(CURL* curl) {
#ifndef PSTUBE_HTTP_HOST
    CURLcode rc=console_curl_apply_network(curl,nullptr);if(rc!=CURLE_OK)return rc;
    return nativeTrustBlob(curl,CURLOPT_PROXY_CAINFO_BLOB);
#else
    (void)curl;return CURLE_OK;
#endif
}
inline CURLcode nativeTrust(CURL* curl) {
#ifndef PSTUBE_HTTP_HOST
    CURLcode rc=nativeTrustBlob(curl,CURLOPT_CAINFO_BLOB);if(rc!=CURLE_OK)return rc;
    rc=curl_easy_setopt(curl,CURLOPT_CAINFO,nullptr);if(rc!=CURLE_OK)return rc;
    return curl_easy_setopt(curl,CURLOPT_CAPATH,nullptr);
#else
    (void)curl;return CURLE_OK;
#endif
}
inline CURLcode nativeMediaTrust(CURL* curl){
#ifndef PSTUBE_HTTP_HOST
    curl_blob blob{const_cast<char*>(NativeMediaTrustRoots),sizeof(NativeMediaTrustRoots)-1,CURL_BLOB_NOCOPY};CURLcode rc=curl_easy_setopt(curl,CURLOPT_CAINFO_BLOB,&blob);if(rc!=CURLE_OK)return rc;rc=curl_easy_setopt(curl,CURLOPT_CAINFO,nullptr);if(rc!=CURLE_OK)return rc;return curl_easy_setopt(curl,CURLOPT_CAPATH,nullptr);
#else
    (void)curl;return CURLE_OK;
#endif
}

}
#include "account_tls.h"
