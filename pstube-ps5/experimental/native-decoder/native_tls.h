#pragma once
namespace pstube_native {
inline CURLcode nativeNetwork(CURL* curl) {
#ifndef PSTUBE_HTTP_HOST
    CURLcode rc=console_curl_apply_network(curl,nullptr);if(rc!=CURLE_OK)return rc;
    return curl_easy_setopt(curl,CURLOPT_PROXY_CAINFO,"/app0/fixtures/pstube-ca.pem");
#else
    (void)curl;return CURLE_OK;
#endif
}
inline CURLcode nativeTrust(CURL* curl) {
    // Keep the verified file-based CA setup. Native audio primes its connection
    // on the UI thread before sequential handoff to the streaming worker.
    (void)curl;return CURLE_OK;
}
}
