#pragma once
#ifdef PSTUBE_PREPARED_TRUST
#include <openssl/ssl.h>
#include <openssl/pem.h>
#include <openssl/err.h>
#endif
namespace pstube_native {
#ifdef PSTUBE_PREPARED_TRUST
// Prepared before browsing; immutable shared trust anchors outlive all CURL contexts.
inline X509_STORE* NativeAccountStore=nullptr;
inline X509_STORE* NativeFullTrustStore=nullptr;
inline bool nativePrimeFullTrust(){
    if(NativeFullTrustStore)return true;
    X509_STORE* store=X509_STORE_new();
    if(!store)return false;
    if(X509_STORE_load_locations(store,"/app0/fixtures/pstube-ca.pem",nullptr)!=1){
        X509_STORE_free(store);
        ERR_clear_error();
        return false;
    }
    NativeFullTrustStore=store;
    return true;
}
inline bool nativePrimeAccountTrust(){if(NativeAccountStore)return true;BIO* bio=BIO_new_mem_buf(NativeMediaTrustRoots,int(sizeof(NativeMediaTrustRoots)-1));X509_STORE* store=X509_STORE_new();if(!bio || !store){BIO_free(bio);X509_STORE_free(store);return false;}unsigned count=0;bool ok=true;for(;;){X509* cert=PEM_read_bio_X509(bio,nullptr,nullptr,nullptr);if(!cert)break;if(X509_STORE_add_cert(store,cert)!=1)ok=false;X509_free(cert);++count;}BIO_free(bio);ERR_clear_error();if(!ok || count!=10){X509_STORE_free(store);return false;}NativeAccountStore=store;return true;}
inline CURLcode nativeAttachAccountStore(CURL*,void* context,void* data){auto* store=static_cast<X509_STORE*>(data);if(!store || X509_STORE_up_ref(store)!=1)return CURLE_SSL_CERTPROBLEM;SSL_CTX_set_cert_store(static_cast<SSL_CTX*>(context),store);return CURLE_OK;}
#endif
#ifdef PSTUBE_PREPARED_TRUST
inline CURLcode nativeUsePreparedStore(CURL* curl,X509_STORE* store){
    CURLcode rc=curl_easy_setopt(curl,CURLOPT_CAINFO_BLOB,nullptr);if(rc!=CURLE_OK)return rc;rc=curl_easy_setopt(curl,CURLOPT_CAINFO,nullptr);if(rc!=CURLE_OK)return rc;rc=curl_easy_setopt(curl,CURLOPT_CAPATH,nullptr);if(rc!=CURLE_OK)return rc;rc=curl_easy_setopt(curl,CURLOPT_SSL_CTX_DATA,store);if(rc!=CURLE_OK)return rc;return curl_easy_setopt(curl,CURLOPT_SSL_CTX_FUNCTION,nativeAttachAccountStore);
}
#endif
inline CURLcode nativeAccountTrust(CURL* curl){
#ifdef PSTUBE_PREPARED_TRUST
    if(NativeAccountStore)return nativeUsePreparedStore(curl,NativeAccountStore);
#endif
    return nativeMediaTrust(curl);
}
inline CURLcode nativeAccountFullTrust(CURL* curl){
#ifdef PSTUBE_PREPARED_TRUST
    if(NativeFullTrustStore)return nativeUsePreparedStore(curl,NativeFullTrustStore);
    curl_easy_setopt(curl,CURLOPT_SSL_CTX_FUNCTION,nullptr);curl_easy_setopt(curl,CURLOPT_SSL_CTX_DATA,nullptr);
#endif
    return nativeTrust(curl);
}
}
