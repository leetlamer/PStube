#include "native_contract.h"
#include <assert.h>
#include <stdio.h>
#include <vector>
#include "../../src/ivf.h"
int main(int argc, char** argv) {
    using namespace pstube_native;
    SceVideodec2DecoderConfigInfo config{};
    void* queue = reinterpret_cast<void*>(0x4000);
    assert(!vp9Config(3840, 2160, nullptr, config));
    assert(vp9Config(2560, 1440, queue, config));
    assert(config.codec_type == 2382845 && config.max_level == 51);
    assert(config.max_width == 2560 && config.max_height == 1440);
    assert(vp9Config(3840, 2160, queue, config) && config.profile == 0);
    assert(!vp9Config(7680, 4320, queue, config));
    AccessUnit units[8]{}; unsigned count = 0;
    const uint8_t one[] = {0x82, 0x49, 0x83, 0x42};
    assert(splitVp9(one, sizeof(one), units, count) && count == 1);
    const uint8_t two[] = {1, 2, 3, 4, 5, 0xc1, 2, 3, 0xc1};
    assert(splitVp9(two, sizeof(two), units, count) && count == 2);
    assert(units[0].size == 2 && units[1].bytes == two + 2 && units[1].size == 3);
    uint8_t bad[] = {1, 2, 3, 4, 5, 0xc1, 2, 4, 0xc1};
    assert(!splitVp9(bad, sizeof(bad), units, count) && count == 0);
    assert(units[0].bytes == nullptr);
    for (size_t n = 0; n < sizeof(two); ++n) {
        // Every truncation must be bounds safe, whether raw AU or invalid index.
        splitVp9(two, n, units, count);
    }
    for (int argument = 1; argument < argc; ++argument) {
        FILE* file = fopen(argv[argument], "rb"); assert(file);
        assert(fseek(file, 0, SEEK_END) == 0);
        long size = ftell(file); assert(size > 0 && size <= 16 * 1024 * 1024);
        rewind(file); std::vector<uint8_t> bytes(static_cast<size_t>(size));
        assert(fread(bytes.data(), 1, bytes.size(), file) == bytes.size()); fclose(file);
        probe::IvfView view; assert(view.open(bytes.data(), bytes.size()));
        const uint8_t* packet = nullptr; size_t length = 0; unsigned packets = 0, frames = 0;
        while (view.next(packet, length)) {
            assert(splitVp9(packet, length, units, count)); ++packets; frames += count;
        }
        assert(packets == view.count);
        printf("VP9 fixture %ux%u packets=%u access_units=%u\n", view.width, view.height, packets, frames);
    }
    puts("PASS: PS5 decoder ABI, VP9 1440p/2160p configuration and superframe bounds");
}
