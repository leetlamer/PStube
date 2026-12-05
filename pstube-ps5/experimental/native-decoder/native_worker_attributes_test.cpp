#include "native_worker_attributes.h"
#include <cassert>
#include <atomic>
#include <cstdio>
static std::atomic<unsigned> completed{0};
static void* work(void*){++completed;return nullptr;}
int main(){pstube_native::NativeWorkerAttributes attributes;assert(!attributes.get());assert(attributes.prepare());const auto* first=attributes.get();assert(first && attributes.prepare() && attributes.get()==first);size_t stack=0;assert(!pthread_attr_getstacksize(first,&stack) && stack==1024*1024);for(unsigned run=0;run<12;++run){pthread_t threads[3];for(auto& t:threads)assert(!pthread_create(&t,attributes.get(),work,nullptr));for(auto t:threads)assert(!pthread_join(t,nullptr));}assert(completed==36);puts("PASS: prepared immutable worker attributes support repeated concurrent thread creation and cleanup");}
