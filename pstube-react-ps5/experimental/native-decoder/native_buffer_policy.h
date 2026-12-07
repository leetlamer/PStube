#pragma once
#include <algorithm>
#include <atomic>
#include <cstdint>

namespace pstube_native {
struct NativeBufferProfile {
    const char* name;
    unsigned seconds;
    unsigned videoMiB;
    unsigned liveMiB;
};

inline const NativeBufferProfile& nativeBufferProfile(unsigned level) {
    static constexpr NativeBufferProfile profiles[] = {
        {"Low", 5, 40, 4}, {"Medium", 30, 64, 8},
        {"High", 50, 128, 16}, {"Highest", 100, 192, 24}
    };
    return profiles[level < 4 ? level : 1];
}

inline unsigned NativeBufferLevel = 1;
inline std::atomic<int64_t> NativeBufferedVideoUs{-1};
inline constexpr uint32_t NativeBufferColor = 0xff86b5ca;
inline int nativeTimelineWidth(int64_t position, int64_t duration) {
    if (duration <= 0 || position <= 0) return 0;
    if (position >= duration) return 1800;
    return static_cast<int>(1800.0 * static_cast<double>(position) / duration);
}
}
