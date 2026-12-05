#pragma once
#include <pthread.h>
namespace pstube_native {
// Immutable after startup. pthread_create only reads the shared attributes.
class NativeWorkerAttributes {
    pthread_attr_t attributes{};bool initialized=false;
public:
    bool prepare(){if(initialized)return true;int rc=pthread_attr_init(&attributes);if(rc)return false;rc=pthread_attr_setstacksize(&attributes,1024*1024);if(rc){pthread_attr_destroy(&attributes);return false;}initialized=true;return true;}
    const pthread_attr_t* get()const{return initialized?&attributes:nullptr;}
    ~NativeWorkerAttributes(){if(initialized)pthread_attr_destroy(&attributes);}
};
inline NativeWorkerAttributes nativeWorkerAttributes;
}
