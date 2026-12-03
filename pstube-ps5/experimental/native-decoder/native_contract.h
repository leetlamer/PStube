#pragma once
#include "third_party/sce_videodec2.h"
#include <stddef.h>
#include <stdint.h>

namespace pstube_native {
// ABI assertions apply on both host and PS5 x86-64. Never pack these structs.
static_assert(sizeof(SceVideodec2DecoderConfigInfo) == 72);
static_assert(offsetof(SceVideodec2DecoderConfigInfo, compute_queue) == 40);
static_assert(sizeof(SceVideodec2DecoderMemoryInfo) == 72);
static_assert(sizeof(SceVideodec2ComputeConfigInfo) == 16);
static_assert(sizeof(SceVideodec2ComputeMemoryInfo) == 24);
static_assert(sizeof(SceVideodec2InputData) == 48);
static_assert(sizeof(SceVideodec2FrameBuffer) == 32);
static_assert(sizeof(SceVideodec2OutputInfo) == 56);

inline bool vp9Config(unsigned width, unsigned height, void* queue,
                      SceVideodec2DecoderConfigInfo& out) {
    out = {};
    if (!queue || width < 16 || height < 16 || width > 3840 || height > 2160)
        return false;
    out.size = sizeof(out);
    out.resource_type = SCE_VIDEODEC2_RESOURCE_COMPUTE;
    out.codec_type = SCE_VIDEODEC2_CODEC_VP9;
    out.profile = 0; // Initial milestone: SDR 8-bit VP9, no HDR/AV1 claim.
    out.max_level = width > 1920 || height > 1088 ? 51 : 41;
    out.max_width = static_cast<int32_t>((width + 15u) & ~15u);
    out.max_height = static_cast<int32_t>((height + 15u) & ~15u);
    out.max_dpb_frames = -1;
    out.pipeline_depth = 4;
    out.compute_queue = reinterpret_cast<uint64_t>(queue);
    out.cpu_affinity = 0x3f;
    out.cpu_priority = 700;
    out.optimize_progressive = 1;
    return true;
}

struct AccessUnit { const uint8_t* bytes = nullptr; size_t size = 0; };
// VP9 superframe index: submit each coded frame separately. This does not decide
// visibility; the native playback adapter must separately suppress alt-ref output.
inline bool splitVp9(const uint8_t* bytes, size_t size, AccessUnit (&out)[8],
                     unsigned& count) {
    count = 0;
    for (auto& unit : out) unit = {};
    if (!bytes || !size || size > 8u * 1024u * 1024u) return false;
    const unsigned marker = bytes[size - 1];
    if ((marker & 0xe0u) != 0xc0u) {
        out[0] = {bytes, size}; count = 1; return true;
    }
    const unsigned frames = (marker & 7u) + 1;
    const unsigned magnitude = ((marker >> 3) & 3u) + 1;
    const size_t indexSize = 2u + frames * magnitude;
    if (size < indexSize || bytes[size - indexSize] != marker) return false;
    size_t cursor = size - indexSize + 1, payload = 0;
    AccessUnit pending[8]{};
    for (unsigned i = 0; i < frames; ++i) {
        uint32_t length = 0;
        for (unsigned j = 0; j < magnitude; ++j)
            length |= static_cast<uint32_t>(bytes[cursor++]) << (8 * j);
        if (!length || length > size - indexSize - payload) return false;
        pending[i] = {bytes + payload, length}; payload += length;
    }
    if (payload != size - indexSize) return false;
    for (unsigned i = 0; i < frames; ++i) out[i] = pending[i];
    count = frames; return true;
}
}
