#include <stdafx.h>
#include "memory.h"

#if defined(__linux__)
#include <sys/mman.h>
#include <unistd.h>
#endif

static constexpr size_t AlignDown(size_t value, size_t alignment) noexcept
{
    return value & ~(alignment - 1);
}

static constexpr size_t AlignUp(size_t value, size_t alignment) noexcept
{
    return (value + (alignment - 1)) & ~(alignment - 1);
}

Memory::Memory()
{
#ifdef _WIN32
    base = (uint8_t*)VirtualAlloc((void*)0x100000000ull, PPC_MEMORY_SIZE, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);

    if (base == nullptr)
        base = (uint8_t*)VirtualAlloc(nullptr, PPC_MEMORY_SIZE, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);

    if (base == nullptr)
        return;

    // Some titles (e.g., GTA IV) legitimately touch low memory (including address 0).
    // Do not install a null-page guard in that case.
#else
    base = (uint8_t*)mmap((void*)0x100000000ull, PPC_MEMORY_SIZE, PROT_READ | PROT_WRITE, MAP_ANON | MAP_PRIVATE, -1, 0);

    if (base == (uint8_t*)MAP_FAILED)
        base = (uint8_t*)mmap(NULL, PPC_MEMORY_SIZE, PROT_READ | PROT_WRITE, MAP_ANON | MAP_PRIVATE, -1, 0);

    if (base == (uint8_t*)MAP_FAILED)
    {
        base = nullptr;
        return;
    }

#if defined(__linux__)
    // Physical memory is visible through three views on the Xbox 360, and the game's Direct3D
    // relies on them aliasing (it builds pointers into one view from addresses in another):
    //   0xA0000000 = physical 0x00000000 (64 KB pages)
    //   0xC0000000 = physical 0x00000000 (16 MB pages)
    //   0xE0000000 = physical 0x00001000 (4 KB pages)
    // Back the 512 MB of physical memory with one shared file and map it at all three.
    {
        constexpr size_t kPhysicalSize = 0x20000000;
        const int fd = memfd_create("liberty-physical", 0);
        if (fd >= 0 && ftruncate(fd, kPhysicalSize) == 0)
        {
            const struct { size_t guest; size_t offset; size_t size; } views[] =
            {
                { 0xA0000000, 0x0000, kPhysicalSize },
                { 0xC0000000, 0x0000, kPhysicalSize },
                { 0xE0000000, 0x1000, kPhysicalSize - 0x1000 },
            };
            for (auto& view : views)
            {
                void* mapped = mmap(base + view.guest, view.size, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_FIXED, fd, view.offset);
                if (mapped == MAP_FAILED)
                    fprintf(stderr, "[Memory] failed to map physical view at 0x%zx\n", view.guest);
            }
        }
        else
        {
            fprintf(stderr, "[Memory] memfd for physical memory failed; physical views will not alias\n");
        }
        if (fd >= 0)
            close(fd);
    }
#endif

    // Some titles (e.g., GTA IV) legitimately touch low memory (including address 0).
    // Do not install a null-page guard in that case.
#endif

    for (size_t i = 0; PPCFuncMappings[i].guest != 0; i++)
    {
        if (PPCFuncMappings[i].host != nullptr)
            InsertFunction(PPCFuncMappings[i].guest, PPCFuncMappings[i].host);
    }

#if defined(__APPLE__)
    // Protect the recomp function lookup table from guest writes.
    // If the game overwrites these host function pointers, it can lead to crashes that look like
    // invalid indirect branches / pointer-authentication failures on arm64e.
    constexpr size_t kPageSize = 0x1000;
    constexpr size_t kFuncTableOffset = PPC_IMAGE_BASE + PPC_IMAGE_SIZE;
    constexpr size_t kFuncTableSize = (PPC_CODE_SIZE * 2) + sizeof(PPCFunc*);
    const size_t protectBegin = AlignDown(kFuncTableOffset, kPageSize);
    const size_t protectEnd = AlignUp(kFuncTableOffset + kFuncTableSize, kPageSize);
    if (protectEnd > protectBegin)
    {
#ifdef _WIN32
        DWORD oldProtect{};
        VirtualProtect(base + protectBegin, protectEnd - protectBegin, PAGE_READONLY, &oldProtect);
#else
        mprotect(base + protectBegin, protectEnd - protectBegin, PROT_READ);
#endif
    }
#endif
    // Not protected elsewhere: the host inserts functions at runtime (video CreateDevice), and
    // a read-only table made those writes fault on Linux.
}

void* MmGetHostAddress(uint32_t ptr)
{
    return g_memory.Translate(ptr);
}
