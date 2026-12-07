#pragma once
#include <quickjs.h>
#include <algorithm>
#include <cstddef>
#include <cstring>
#include <new>

namespace pstube_react {
// Only the browse thread uses QuickJS. Reserve its backing blocks separately
// so loading thumbnails and starting the player cannot exhaust the UI heap.
class ReactHeap {
    struct alignas(16) Block {
        Block* previous;
        Block* next;
        unsigned order;
        bool available;
    };
    static constexpr unsigned MaxOrder = 25;
    static constexpr size_t bytes(unsigned order) { return size_t{1} << order; }
    alignas(Block) unsigned char storage[1u << MaxOrder];
    Block* freeLists[MaxOrder + 1]{};
    size_t peak = 0;

    void insert(Block* block, unsigned order) {
        block->order = order;
        block->available = true;
        block->previous = nullptr;
        block->next = freeLists[order];
        if (block->next) block->next->previous = block;
        freeLists[order] = block;
    }
    void remove(Block* block) {
        if (block->previous) block->previous->next = block->next;
        else freeLists[block->order] = block->next;
        if (block->next) block->next->previous = block->previous;
        block->available = false;
    }
    static ReactHeap& heap(JSMallocState* state) {
        return *static_cast<ReactHeap*>(state->opaque);
    }
    static Block* header(const void* data) {
        return reinterpret_cast<Block*>(static_cast<unsigned char*>(const_cast<void*>(data)) - sizeof(Block));
    }
    static size_t capacity(const void* data) {
        return data ? bytes(header(data)->order) - sizeof(Block) : 0;
    }
    static void* allocate(JSMallocState* state, size_t size) {
        if (!size || size > bytes(MaxOrder) - sizeof(Block)) return nullptr;
        unsigned order = 0;
        while (bytes(order) < size + sizeof(Block)) ++order;
        if (bytes(order) > state->malloc_limit - state->malloc_size) return nullptr;
        auto& pool = heap(state);
        unsigned found = order;
        while (found <= MaxOrder && !pool.freeLists[found]) ++found;
        if (found > MaxOrder) return nullptr;
        Block* block = pool.freeLists[found];
        pool.remove(block);
        auto* base = reinterpret_cast<unsigned char*>(block);
        while (found > order) {
            --found;
            pool.insert(new (base + bytes(found)) Block{}, found);
        }
        block->order = order;
        state->malloc_size += bytes(order);
        ++state->malloc_count;
        pool.peak = std::max(pool.peak, state->malloc_size);
        return base + sizeof(Block);
    }
    static void release(JSMallocState* state, void* data) {
        if (!data) return;
        auto& pool = heap(state);
        Block* block = header(data);
        unsigned order = block->order;
        state->malloc_size -= bytes(order);
        --state->malloc_count;
        size_t offset = reinterpret_cast<unsigned char*>(block) - pool.storage;
        while (order < MaxOrder) {
            size_t other = offset ^ bytes(order);
            auto* buddy = reinterpret_cast<Block*>(pool.storage + other);
            if (!buddy->available || buddy->order != order) break;
            pool.remove(buddy);
            offset = std::min(offset, other);
            ++order;
        }
        pool.insert(reinterpret_cast<Block*>(pool.storage + offset), order);
    }
    static void* resize(JSMallocState* state, void* data, size_t size) {
        if (!size) { release(state, data); return nullptr; }
        if (!data) return allocate(state, size);
        size_t old = capacity(data);
        if (size <= old) return data;
        void* next = allocate(state, size);
        if (next) { std::memcpy(next, data, old); release(state, data); }
        return next;
    }
public:
    JSRuntime* start() {
        std::fill_n(freeLists, MaxOrder + 1, nullptr);
        peak = 0;
        insert(new (storage) Block{}, MaxOrder);
        static const JSMallocFunctions functions{allocate, release, resize, capacity};
        return JS_NewRuntime2(&functions, this);
    }
    size_t highWater() const { return peak; }
};
}
