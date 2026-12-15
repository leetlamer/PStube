#pragma once
#include <string>
#include <stdlib.h>
#ifdef PSTUBE_NATIVE_HTTPS
#include <openssl/rand.h>
#endif
namespace pstube_native {
inline std::string newPlaybackNonce(){
    unsigned char random[16];
#ifdef PSTUBE_NATIVE_HTTPS
    if(RAND_bytes(random,sizeof(random))!=1)return {};
#else
    arc4random_buf(random,sizeof(random));
#endif
    static constexpr char alphabet[]="ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";
    std::string nonceText(16,'_');for(size_t i=0;i<16;++i)nonceText[i]=alphabet[random[i]&63];
    return nonceText;
}
}
