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
inline bool directory(const char* path, bool create,bool* missing=nullptr) {
    if(missing)*missing=false;
    int fd=open(path,O_RDONLY|O_DIRECTORY|O_NOFOLLOW);
    if(fd<0 && create && errno==ENOENT){
        if(mkdir(path,0777) && errno!=EEXIST)return false;
        fd=open(path,O_RDONLY|O_DIRECTORY|O_NOFOLLOW);
    }
    if(fd<0){if(missing)*missing=errno==ENOENT;return false;}
    struct stat st{};
    bool ok=fstat(fd,&st)==0 && S_ISDIR(st.st_mode);
    if(ok && create && (st.st_mode&07777)!=0777)
        ok=fchmod(fd,0777)==0 && fstat(fd,&st)==0 && (st.st_mode&07777)==0777;
    return close(fd)==0 && ok;
}
inline bool prepare() {
    // A PKG installation has no extracted folder. Never create its parent
    // or change permissions on an existing install.
    bool missing=false;
    if(!directory(PSTUBE_ROOT,false,&missing)){
        if(!missing || mkdir(PSTUBE_ROOT,0777)!=0 || !directory(PSTUBE_ROOT,true))return false;
    }
    bool settings=directory(PSTUBE_SETTINGS,true);
    bool cache=directory(PSTUBE_CACHE,true);
    bool logs=directory(PSTUBE_LOGS,true);
    return settings && cache && logs;
}
inline bool allowed(const char* path) {
    if(!path || !*path){errno=EINVAL;return false;}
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
// Keep lookup and validation on the same descriptor. Some mounted title
// paths support open/fstat even when path-based lstat cannot be relied upon.
inline int openRegular(const char* path,struct stat& info){
    if(!allowed(path)){errno=EACCES;return -1;}
    int fd=open(path,O_RDONLY|O_NOFOLLOW|O_NONBLOCK);
    if(fd<0)return -1;
    int rc=fstat(fd,&info);
    if(rc==0 && S_ISREG(info.st_mode))return fd;
    int error=rc==0?EINVAL:errno;
    close(fd);
    errno=error;
    return -1;
}
inline FILE* readFile(const char* path,struct stat* result=nullptr) {
    struct stat st{};
    int fd=openRegular(path,st);
    if(fd<0)return nullptr;
    if(result)*result=st;
    if(auto file=fdopen(fd,"rb"))return file;
    const int error=errno;
    close(fd);
    errno=error;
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

// Rotate a regular log within the title directory. A failed rename must never
// discard the session being investigated. Opening the new log is exclusive.
inline FILE* startLog(const char* current,const char* previous) {
    if(!allowed(current) || !allowed(previous) || !strcmp(current,previous))return nullptr;
    // On a clean install create first, without depending on lstat/errno in
    // the title runtime. Only rotate an existing, readable regular file.
    auto create=[&](){return open(current,O_WRONLY|O_CREAT|O_EXCL|O_NOFOLLOW,0600);};
    int fd=create();
    if(fd<0){
        auto existing=readFile(current);
        if(!existing || fclose(existing)!=0 || rename(current,previous)!=0)return nullptr;
        fd=create();
        if(fd<0)return nullptr;
    }
    if(auto file=fdopen(fd,"wb"))return file;
    close(fd);
    return nullptr;
}
}
