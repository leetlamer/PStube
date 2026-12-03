#pragma once
#include <stdint.h>
#include <stddef.h>
namespace pstube_native {
// Ownership transfers for caller-owned input/output ranges only. Cache flushing
// is not a GPU completion fence and never replaces native API/error checks.
template<class Visitor> inline bool visitTransferLines(const void* address,size_t bytes,Visitor visitor){
    if(!bytes)return true;if(!address)return false;uintptr_t start=reinterpret_cast<uintptr_t>(address);
    if(bytes-1>UINTPTR_MAX-start)return false;uintptr_t first=start&~uintptr_t(63),last=(start+bytes-1)&~uintptr_t(63);
    for(uintptr_t line=first;;line+=64){visitor(line);if(line==last)break;}return true;
}
#ifndef PSTUBE_REGISTERED_TITLE
// CPU-only tests may model a device publishing data at this transfer boundary.
inline thread_local void (*HostCacheTransferObserver)(const void*,size_t)=nullptr;
#endif
inline bool transferNativeCache(const void* address,size_t bytes){
    bool ok=visitTransferLines(address,bytes,[](uintptr_t line){
#if defined(__x86_64__)
        __asm__ volatile("clflush (%0)" : : "r"(line) : "memory");
#else
        (void)line; // ARM host mocks share CPU memory; no native GPU inference.
#endif
    });
    if(!ok)return false;
#if defined(__x86_64__)
    __asm__ volatile("mfence" ::: "memory");
#else
    __sync_synchronize();
#endif
#ifndef PSTUBE_REGISTERED_TITLE
    if(HostCacheTransferObserver)HostCacheTransferObserver(address,bytes);
#endif
    return true;
}
}
