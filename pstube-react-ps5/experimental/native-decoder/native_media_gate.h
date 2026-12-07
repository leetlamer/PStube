#pragma once
#include <pthread.h>
#include <atomic>
namespace pstube_native {
inline pthread_mutex_t MediaAudioParserMutex=PTHREAD_MUTEX_INITIALIZER;
inline pthread_mutex_t MediaVideoAudioMutex=PTHREAD_MUTEX_INITIALIZER;
inline bool MediaSerializeAudioParser=false;
inline bool MediaFairAudioParser=false;
inline bool MediaSerializeVideoAudio=false;
inline std::atomic<unsigned> MediaParserWaiters{0};
}
