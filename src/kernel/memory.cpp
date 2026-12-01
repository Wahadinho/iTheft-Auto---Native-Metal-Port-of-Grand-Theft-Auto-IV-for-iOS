#include <stdafx.h>
#include "memory.h"

#if defined(__linux__)
#include <sys/mman.h>
#include <unistd.h>
#endif

#ifdef _WIN32
#include <os/wine.h>
#include <cstdlib>
#include <vector>
#endif

namespace
{
    // The three Xbox 360 views of the 512 MB of physical memory. GTA IV's Direct3D builds a
    // pointer in one view from an address in another, so they have to be the same bytes:
    //   0xA0000000 = physical 0          (64 KB pages)
    //   0xC0000000 = physical 0          (16 MB pages)
    //   0xE0000000 = physical 0x1000     (4 KB pages; the whole view is shifted by one page)
    constexpr size_t kPhysicalSize = 0x20000000;
    constexpr size_t kPage = 0x1000;

    void CheckPhysicalAlias(uint8_t* base)
    {
        auto* a = reinterpret_cast<volatile uint32_t*>(base + 0xA0000000);
        auto* c = reinterpret_cast<volatile uint32_t*>(base + 0xC0000000);
        auto* e = reinterpret_cast<volatile uint32_t*>(base + 0xE0000000);
        a[kPage / sizeof(uint32_t)] = 0xA11A5100u;
        const bool aliasC = c[kPage / sizeof(uint32_t)] == 0xA11A5100u;
        const bool aliasE = e[0] == 0xA11A5100u;
        a[0] = 0xA11A5101u;
        const bool eSkipsFirstPage = e[0] != 0xA11A5101u;
        a[0] = 0;
        a[kPage / sizeof(uint32_t)] = 0;
    fprintf(stderr, "[Memory] physical views: A=C %s, A+4KiB=E %s, E skips physical 0 %s\n",
        aliasC ? "yes" : "NO", aliasE ? "yes" : "NO", eSkipsFirstPage ? "yes" : "NO");
    fflush(stderr);
    }

#ifdef _WIN32
#ifndef MEM_RESERVE_PLACEHOLDER
#define MEM_RESERVE_PLACEHOLDER 0x00040000
#endif
#ifndef MEM_REPLACE_PLACEHOLDER
#define MEM_REPLACE_PLACEHOLDER 0x00004000
#endif
#ifndef MEM_PRESERVE_PLACEHOLDER
#define MEM_PRESERVE_PLACEHOLDER 0x00000002
#endif

    using VirtualAlloc2Fn = void* (WINAPI*)(HANDLE, void*, SIZE_T, ULONG, ULONG, void*, ULONG);

    VirtualAlloc2Fn LoadVirtualAlloc2()
    {
        return reinterpret_cast<VirtualAlloc2Fn>(GetProcAddress(GetModuleHandleW(L"kernelbase.dll"), "VirtualAlloc2"));
    }

    bool EnableLockMemoryPrivilege()
    {
        HANDLE token = nullptr;
        if (!OpenProcessToken(GetCurrentProcess(), TOKEN_ADJUST_PRIVILEGES | TOKEN_QUERY, &token))
            return false;
        TOKEN_PRIVILEGES tp{};
        tp.PrivilegeCount = 1;
        tp.Privileges[0].Attributes = SE_PRIVILEGE_ENABLED;
        const BOOL lookedUp = LookupPrivilegeValueW(nullptr, L"SeLockMemoryPrivilege", &tp.Privileges[0].Luid);
        if (!lookedUp || !AdjustTokenPrivileges(token, FALSE, &tp, 0, nullptr, nullptr) || GetLastError() != ERROR_SUCCESS)
        {
            CloseHandle(token);
            return false;
        }
        CloseHandle(token);
        return true;
    }

    uint8_t* CommitGuest(void* preferred)
    {
        uint8_t* base = static_cast<uint8_t*>(VirtualAlloc(preferred, PPC_MEMORY_SIZE, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
        if (base == nullptr)
            base = static_cast<uint8_t*>(VirtualAlloc(nullptr, PPC_MEMORY_SIZE, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
        return base;
    }

    // Wine 8+ delivers a syscall instruction inside the exe to ntdll, so the memfd maps are done
    // by tools/wine/alias.c, loaded with LD_PRELOAD. It publishes the helper's address here.
    bool MapWineAliases(uint8_t* base)
    {
        const char* spec = getenv("RELIBERTY_MAP_PHYSICAL");
        if (spec == nullptr || spec[0] == '\0')
        {
            fprintf(stderr, "[Memory] Wine physical views need LD_PRELOAD of tools/wine/libreliberty_alias.so\n");
            return false;
        }
        const auto map = reinterpret_cast<int (*)(void*)>(strtoull(spec, nullptr, 16));
        if (map == nullptr)
            return false;
        return map(base) == 0;
    }

    // MapViewOfFile's file offset and view base must both be multiples of 64 KB, and the 4 KB
    // view is shifted by one page for its entire 512 MB, so a section cannot express it. AWE
    // maps the same physical pages at page granularity. The last 64 KB of the guest space holds
    // the tail of that view (15 pages) plus the one page past it, which is a private page.
    uint8_t* MapAweAliases()
    {
        VirtualAlloc2Fn alloc2 = LoadVirtualAlloc2();
        if (alloc2 == nullptr)
        {
            fprintf(stderr, "[Memory] VirtualAlloc2 is not available; physical views will not alias\n");
            return nullptr;
        }
        if (!EnableLockMemoryPrivilege())
            fprintf(stderr, "[Memory] SeLockMemoryPrivilege is not enabled; AWE allocation will likely fail\n");

        uint8_t* region = static_cast<uint8_t*>(alloc2(nullptr, reinterpret_cast<void*>(0x100000000ull), PPC_MEMORY_SIZE,
            MEM_RESERVE | MEM_RESERVE_PLACEHOLDER, PAGE_NOACCESS, nullptr, 0));
        if (region == nullptr)
            region = static_cast<uint8_t*>(alloc2(nullptr, nullptr, PPC_MEMORY_SIZE,
                MEM_RESERVE | MEM_RESERVE_PLACEHOLDER, PAGE_NOACCESS, nullptr, 0));
        if (region == nullptr)
            return nullptr;

        const struct { size_t size; bool physical; } pieces[] = {
            { 0xA0000000, false },
            { 0x20000000, true },
            { 0x20000000, true },
            { 0x1FFF0000, true },
            { 0x00010000, true },
        };

        uint8_t* rest = region;
        size_t restSize = PPC_MEMORY_SIZE;
        std::vector<void*> allocated;
        bool splitOk = true;
        for (const auto& piece : pieces)
        {
            if (piece.size < restSize)
            {
                if (!VirtualFree(rest + piece.size, restSize - piece.size, MEM_RELEASE | MEM_PRESERVE_PLACEHOLDER))
                {
                    splitOk = false;
                    break;
                }
            }
            const ULONG type = MEM_RESERVE | MEM_REPLACE_PLACEHOLDER | (piece.physical ? MEM_PHYSICAL : MEM_COMMIT);
            void* placed = alloc2(nullptr, rest, piece.size, type, PAGE_READWRITE, nullptr, 0);
            if (placed == nullptr)
            {
                splitOk = false;
                break;
            }
            allocated.push_back(placed);
            rest += piece.size;
            restSize -= piece.size;
        }

        auto releaseAll = [&]() {
            for (void* block : allocated)
                VirtualFree(block, 0, MEM_RELEASE);
            if (restSize != 0)
                VirtualFree(rest, 0, MEM_RELEASE);
        };

        if (!splitOk)
        {
            fprintf(stderr, "[Memory] failed to reserve guest memory for AWE (%lu)\n", GetLastError());
            releaseAll();
            return nullptr;
        }

        constexpr size_t kPhysPages = kPhysicalSize / kPage;
        ULONG_PTR count = kPhysPages;
        std::vector<ULONG_PTR> pages(count);
        ULONG_PTR privateCount = 1;
        ULONG_PTR privatePage = 0;
        if (!AllocateUserPhysicalPages(GetCurrentProcess(), &count, pages.data()) || count != kPhysPages
            || !AllocateUserPhysicalPages(GetCurrentProcess(), &privateCount, &privatePage))
        {
            fprintf(stderr, "[Memory] AllocateUserPhysicalPages failed (%lu). Grant \"Lock pages in memory\" to this account.\n", GetLastError());
            if (count != 0 && count != kPhysPages)
                FreeUserPhysicalPages(GetCurrentProcess(), &count, pages.data());
            else if (count == kPhysPages)
                FreeUserPhysicalPages(GetCurrentProcess(), &count, pages.data());
            releaseAll();
            return nullptr;
        }

        auto mapPages = [](void* address, ULONG_PTR pageCount, ULONG_PTR* pfns) {
            return MapUserPhysicalPages(address, pageCount, pfns) != FALSE;
        };
        constexpr size_t kEMainPages = 0x1FFF0000 / kPage;
        ULONG_PTR tail[16];
        for (int i = 0; i < 15; i++)
            tail[i] = pages[static_cast<size_t>(kEMainPages) + 1 + i];
        tail[15] = privatePage;

        const bool mapped = mapPages(region + 0xA0000000, kPhysPages, pages.data())
            && mapPages(region + 0xC0000000, kPhysPages, pages.data())
            && mapPages(region + 0xE0000000, kEMainPages, pages.data() + 1)
            && mapPages(region + 0xFFFF0000, 16, tail);
        if (!mapped)
        {
            fprintf(stderr, "[Memory] MapUserPhysicalPages failed (%lu)\n", GetLastError());
            ULONG_PTR freeCount = kPhysPages;
            FreeUserPhysicalPages(GetCurrentProcess(), &freeCount, pages.data());
            freeCount = 1;
            FreeUserPhysicalPages(GetCurrentProcess(), &freeCount, &privatePage);
            releaseAll();
            return nullptr;
        }

        memset(region + 0xA0000000, 0, kPhysicalSize);
        memset(region + 0xFFFFF000, 0, kPage);
        return region;
    }
#endif
}

Memory::Memory()
{
#ifdef _WIN32
    {
        const char* text = "[Memory] allocating guest memory\n";
        DWORD written = 0;
        WriteFile(GetStdHandle(STD_ERROR_HANDLE), text, (DWORD)strlen(text), &written, nullptr);
    }
#else
    fprintf(stderr, "[Memory] allocating guest memory\n");
#endif
#ifdef _WIN32
    if (DetectWine())
    {
        base = CommitGuest(reinterpret_cast<void*>(0x100000000ull));
        if (base != nullptr && !MapWineAliases(base))
            fprintf(stderr, "[Memory] Wine physical views were not mapped\n");
    }
    else
    {
        base = MapAweAliases();
        if (base == nullptr)
        {
            fprintf(stderr, "[Memory] AWE physical views unavailable; falling back to a single allocation\n");
            base = CommitGuest(reinterpret_cast<void*>(0x100000000ull));
        }
    }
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
    // Back the 512 MB of physical memory with one shared file and map it at all three views.
    {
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
#endif

    if (base == nullptr)
    {
        fprintf(stderr, "[Memory] guest allocation failed\n");
        return;
    }
    fprintf(stderr, "[Memory] guest base %p\n", static_cast<void*>(base));

    // Some titles (e.g., GTA IV) legitimately touch low memory (including address 0).
    // Do not install a null-page guard in that case.
    CheckPhysicalAlias(base);

    for (size_t i = 0; PPCFuncMappings[i].guest != 0; i++)
    {
        if (PPCFuncMappings[i].host != nullptr)
            InsertFunction(PPCFuncMappings[i].guest, PPCFuncMappings[i].host);
    }

    // Not protected: the host inserts functions at runtime (video CreateDevice), and
    // a read-only table made those writes fault on Linux.
}

void* MmGetHostAddress(uint32_t ptr)
{
    return g_memory.Translate(ptr);
}
