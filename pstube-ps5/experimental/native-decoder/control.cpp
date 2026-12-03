// PStube native-title test launcher; ABI from the public shsrv-derived controller.
// GPL-3.0-or-later. Launches only the collision-checked probe title.
#include <stdint.h>
#include <stdio.h>
#include <unistd.h>
#include <dlfcn.h>
struct LaunchContext {
    uint32_t size, userId, options;
    uint64_t crashReport;
    uint32_t flags;
};
int main() {
    FILE* log = fopen("/data/pstube-native-control.log", "w");
    if (!log) return 1;
    void* users = dlopen("libSceUserService.sprx", RTLD_LAZY);
    void* system = dlopen("libSceSystemService.sprx", RTLD_LAZY);
    auto init = reinterpret_cast<int(*)(void*)>(users ? dlsym(users,"sceUserServiceInitialize") : nullptr);
    auto user = reinterpret_cast<int(*)(uint32_t*)>(users ? dlsym(users,"sceUserServiceGetForegroundUser") : nullptr);
    auto launch = reinterpret_cast<int(*)(const char*,char**,LaunchContext*)>(system ? dlsym(system,"sceSystemServiceLaunchApp") : nullptr);
    fprintf(log,"PStube native launcher title=PPSA99921 uid=%u symbols=%d\n",static_cast<unsigned>(getuid()),init && user && launch);
    fflush(log);
    if (!init || !user || !launch) { fclose(log); return 1; }
    int rc = init(nullptr); fprintf(log,"user_init=0x%08x\n",static_cast<unsigned>(rc));
    LaunchContext context{}; // Same zero-initialized context as public controller.
    rc = user(&context.userId); fprintf(log,"foreground_user_rc=0x%08x\n",static_cast<unsigned>(rc)); fflush(log);
    if (rc == 0) { char* args[] = {nullptr}; rc = launch("PPSA99921",args,&context); }
    fprintf(log,"launch_rc=0x%08x\n",static_cast<unsigned>(rc)); fclose(log);
    return rc < 0 ? 1 : 0;
}
