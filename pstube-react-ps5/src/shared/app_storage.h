#pragma once
#include <cerrno>
#include <initializer_list>
#include <cstdio>
#include <cstring>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

// The loader mounts /app0 for bundled assets. Only the installed title's
// PStube folder is eligible for runtime data.
#ifndef PSTUBE_STORAGE_TEST
#define PSTUBE_ROOT "/data/homebrew/PStube"
#endif
#define PSTUBE_SETTINGS PSTUBE_ROOT "/settings"
#define PSTUBE_CACHE PSTUBE_ROOT "/cache"
#define PSTUBE_LOGS PSTUBE_ROOT "/logs"

namespace appStorage {
inline bool directory(const char* path, bool create) {
    int fd=open(path,O_RDONLY|O_DIRECTORY|O_NOFOLLOW);
    if(fd<0 && create && errno==ENOENT){
        if(mkdir(path,0777) && errno!=EEXIST)return false;
        fd=open(path,O_RDONLY|O_DIRECTORY|O_NOFOLLOW);
    }
    if(fd<0)return false;
    struct stat st{};
    bool ok=fstat(fd,&st)==0 && S_ISDIR(st.st_mode);
    if(ok && create && (st.st_mode&07777)!=0777)
        ok=fchmod(fd,0777)==0 && fstat(fd,&st)==0 && (st.st_mode&07777)==0777;
    return close(fd)==0 && ok;
}
inline bool prepare() {
    // A PKG installation has no extracted folder. Never create its parent
    // or change permissions on an existing install.
    if(!directory(PSTUBE_ROOT,false)){
        if(errno!=ENOENT || mkdir(PSTUBE_ROOT,0777)!=0 || !directory(PSTUBE_ROOT,true))return false;
    }
    bool settings=directory(PSTUBE_SETTINGS,true);
    bool cache=directory(PSTUBE_CACHE,true);
    bool logs=directory(PSTUBE_LOGS,true);
    return settings && cache && logs;
}
inline bool allowed(const char* path) {
#if defined(__PROSPERO__) || defined(PSTUBE_STORAGE_TEST) || defined(PSTUBE_TITLE_STORAGE)
    for(const char* dir:{PSTUBE_SETTINGS,PSTUBE_CACHE,PSTUBE_LOGS}){
        size_t n=strlen(dir);
        if(strncmp(path,dir,n) || path[n]!='/')continue;
        const char* name=path+n+1;
        return *name && !strchr(name,'/') && strcmp(name,".") && strcmp(name,"..") &&
               directory(PSTUBE_ROOT,false) && directory(dir,false);
    }
    errno=EACCES;
    return false;
#else
    return path && *path; // Host tests supply isolated temporary directories.
#endif
}
inline FILE* readFile(const char* path) {
    if(!allowed(path))return nullptr;
    int fd=open(path,O_RDONLY|O_NOFOLLOW|O_NONBLOCK);
    if(fd<0)return nullptr;
    struct stat st{};
    if(fstat(fd,&st)==0 && S_ISREG(st.st_mode)){
        if(auto file=fdopen(fd,"rb"))return file;
    }
    close(fd);
    return nullptr;
}
// Never truncate a link or a file planted in a shared directory. Stale
// scratch files left by a crash can safely be unlinked before exclusive creation.
inline int scratch(const char* path) {
    if(!allowed(path))return -1;
    if(unlink(path) && errno!=ENOENT)return -1;
    return open(path,O_WRONLY|O_CREAT|O_EXCL|O_NOFOLLOW,0600);
}
inline FILE* writeFile(const char* path) {
    int fd=scratch(path);
    if(fd<0)return nullptr;
    FILE* file=fdopen(fd,"wb");
    if(!file)close(fd);
    return file;
}
}
