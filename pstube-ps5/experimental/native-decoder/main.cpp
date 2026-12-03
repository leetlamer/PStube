// PStube native-title decoder reachability diagnostic. No decoder is created.
#include "native_contract.h"
#include <fcntl.h>
#include <stdio.h>
#include <unistd.h>
extern "C" int sceUserServiceInitialize(const void*);
extern "C" int sceUserServiceGetInitialUser(int*);
// The converter requires a RELRO section even for this small diagnostic.
__attribute__((used, section(".data.rel.ro")))
const char* const nativeProbeName = "PStube native decoder query 0.21";
int main(int, char**) {
    const char* path = "/download0/pstube-native-v021.log";
    int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0600);
    auto note = [fd](const char* text) {
        puts(text);
        if (fd >= 0) {
            size_t left = 0; while (text[left]) ++left;
            const char* at = text;
            while (left) { ssize_t n = write(fd, at, left); if (n <= 0) break; at += n; left -= static_cast<size_t>(n); }
            (void)write(fd, "\n", 1);
        }
    };
    note("PStube native probe 0.21: query-only; hardware_decode_tested=0");
    char line[256]; int user = -1;
    int init = sceUserServiceInitialize(nullptr);
    int rc = sceUserServiceGetInitialUser(&user);
    snprintf(line, sizeof(line), "context uid=%u user_init=0x%08x user_rc=0x%08x real_user=%d log_open=%d", static_cast<unsigned>(getuid()), static_cast<unsigned>(init), static_cast<unsigned>(rc), rc == 0 && user >= 0, fd >= 0);
    note(line);
    SceVideodec2ComputeMemoryInfo memory{}; memory.size = sizeof(memory);
    note("enter QueryComputeMemoryInfo");
    rc = sceVideodec2QueryComputeMemoryInfo(&memory);
    snprintf(line, sizeof(line), "query rc=0x%08x shared_bytes=%llu; exports/query do not prove decode", static_cast<unsigned>(rc), static_cast<unsigned long long>(memory.cpu_gpu_size));
    note(line);
    note("complete allocations=0 decoders=0 decoded_pictures=0 settings_changed=0");
    if (fd >= 0) close(fd);
    return rc == 0 ? 0 : 1;
}
