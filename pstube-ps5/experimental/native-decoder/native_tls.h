#pragma once
namespace pstube_native {
inline CURLcode nativeTrust(CURL* curl) {
    // Keep the verified file-based CA setup. Native audio primes its connection
    // on the UI thread before sequential handoff to the streaming worker.
    (void)curl;return CURLE_OK;
}
}
