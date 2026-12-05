#define PSTUBE_PREPARED_TRUST
#include <curl/curl.h>
#include <cassert>
#include <cstdio>
CURLcode console_curl_apply_network(CURL*,const void*){return CURLE_OK;}
#include "native_tls.h"
int main(){using namespace pstube_native;assert(nativePrimeAccountTrust());auto* original=NativeAccountStore;assert(sk_X509_OBJECT_num(X509_STORE_get0_objects(original))==10);for(unsigned i=0;i<100;++i){SSL_CTX* context=SSL_CTX_new(TLS_client_method());assert(context);SSL_CTX_set_verify(context,SSL_VERIFY_PEER,nullptr);assert(nativeAttachAccountStore(nullptr,context,original)==CURLE_OK && SSL_CTX_get_cert_store(context)==original && SSL_CTX_get_verify_mode(context)==SSL_VERIFY_PEER);SSL_CTX_free(context);}assert(nativePrimeAccountTrust() && NativeAccountStore==original && sk_X509_OBJECT_num(X509_STORE_get0_objects(original))==10);assert(nativeAttachAccountStore(nullptr,nullptr,nullptr)==CURLE_SSL_CERTPROBLEM);X509_STORE_free(NativeAccountStore);NativeAccountStore=nullptr;puts("PASS: ten existing trust anchors preloaded once, 100 reference-counted SSL context attachments, verification mode preserved and missing-store rejection");}
