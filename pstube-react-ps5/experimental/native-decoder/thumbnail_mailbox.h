#pragma once
#include <pthread.h>
#include <string>
#include <vector>
#include <memory>
#include "../../src/shared/core.h"
namespace smarttube {struct Image;}
namespace pstube_native {
struct ThumbnailPacket {std::shared_ptr<smarttube::Image> image;std::string id,title;smarttube::Video metadata;bool hasMetadata=false;std::vector<char> bytes;size_t count=0;bool alternative=false,square=false;const char* external=nullptr;size_t capacity=0;std::shared_ptr<void> owner;
    const char* data()const{return external?external:bytes.data();}
    size_t size()const{return external?capacity:bytes.size();}};
class ThumbnailMailbox {
    pthread_mutex_t mutex=PTHREAD_MUTEX_INITIALIZER;pthread_cond_t changed=PTHREAD_COND_INITIALIZER;
    bool pending=false,closed=false;ThumbnailPacket packet;
public:
    bool publish(ThumbnailPacket&& value){pthread_mutex_lock(&mutex);while(pending && !closed)pthread_cond_wait(&changed,&mutex);if(closed){pthread_mutex_unlock(&mutex);return false;}packet=std::move(value);pending=true;pthread_mutex_unlock(&mutex);return true;}
    bool take(ThumbnailPacket& value){pthread_mutex_lock(&mutex);bool ready=pending;if(ready){value=std::move(packet);pending=false;pthread_cond_broadcast(&changed);}pthread_mutex_unlock(&mutex);return ready;}
    void close(){pthread_mutex_lock(&mutex);closed=true;pthread_cond_broadcast(&changed);pthread_mutex_unlock(&mutex);}
    ~ThumbnailMailbox(){close();pthread_cond_destroy(&changed);pthread_mutex_destroy(&mutex);}
};
}
