#pragma once

#include "mutex.h"
#include <chrono>
#include <map>
#include <unordered_map>

struct Heap
{
    Mutex mutex;
    O1HeapInstance* heap;

    Mutex physicalMutex;
    O1HeapInstance* physicalHeap = nullptr; // unused: physical memory uses the allocator below

    // Physical memory: 512 MB at guest 0xA0000000 (the Xbox 360's physical address space, seen
    // through the 64 KB page view). Keeping it to one 512 MB window makes GPU (physical) addresses
    // map back to exactly one guest address: guest = 0xA0000000 + physical.
    static constexpr uint32_t PhysicalBase = 0xA0000000;
    static constexpr uint32_t PhysicalSize = 0x20000000;
    std::map<uint32_t, uint32_t> physicalFree;                              // offset -> size
    std::unordered_map<uint32_t, std::pair<uint32_t, uint32_t>> physicalUsed; // aligned -> (block, size)
    std::unordered_map<uint32_t, uint32_t> physicalRequested;               // aligned -> requested size
    std::unordered_map<uint32_t, uint32_t> physicalCaller;                  // aligned -> guest LR (diagnostics)
    uint64_t physicalInUse = 0, physicalAllocCount = 0, physicalFreeCount = 0, physicalFreeMisses = 0;
    std::chrono::steady_clock::time_point physicalLastReport{};

    bool IsPhysical(const void* ptr) const;

    void Init();

    void* Alloc(size_t size);
    void* AllocPhysical(size_t size, size_t alignment);
    void Free(void* ptr);

    size_t Size(void* ptr);

    template<typename T, typename... Args>
    T* Alloc(Args&&... args)
    {
        T* obj = (T*)Alloc(sizeof(T));
        new (obj) T(std::forward<Args>(args)...);
        return obj;
    }

    template<typename T, typename... Args>
    T* AllocPhysical(Args&&... args)
    {
        T* obj = (T*)AllocPhysical(sizeof(T), alignof(T));
        new (obj) T(std::forward<Args>(args)...);
        return obj;
    }
};

extern Heap g_userHeap;
