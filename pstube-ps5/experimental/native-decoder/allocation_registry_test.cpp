#include "allocation_registry.h"
#include <cassert>
#include <cstdlib>
#include <cstdio>
#include <thread>
#include <vector>
int main(){pstube_native::AllocationRegistry registry;std::vector<void*> blocks;
for(unsigned i=0;i<pstube_native::AllocationRegistry::TrackedCapacity;++i){void* p=malloc(32);assert(p);blocks.push_back(p);registry.remember(p,i+1);}
for(unsigned i=0;i<blocks.size();++i)assert(registry.sizeOf(blocks[i])==i+1);
int unknown=0;registry.remember(&unknown,55);assert(!registry.sizeOf(&unknown));
for(unsigned i=0;i<blocks.size();i+=2)registry.forget(blocks[i]);for(unsigned i=1;i<blocks.size();i+=2){registry.remember(blocks[i],999);assert(registry.sizeOf(blocks[i])==999);}
for(auto p:blocks){registry.forget(p);free(p);}assert(!registry.sizeOf(nullptr));
std::vector<std::thread> threads;for(unsigned t=0;t<4;++t)threads.emplace_back([&]{for(unsigned i=0;i<2000;++i){void* p=malloc(64);registry.remember(p,64);assert(registry.sizeOf(p)==64);registry.forget(p);assert(!registry.sizeOf(p));free(p);}});for(auto& t:threads)t.join();puts("PASS: bounded exact-size registry, full-table rejection, collision/tombstone reuse and concurrent tracking");}
