#include <stdafx.h>
#include "memory.h"

#if defined(__linux__)
#include <sys/mman.h>
#include <unistd.h>
#elif defined(__APPLE__)
#include <sys/mman.h>
#include <unistd.h>
#include <mach/mach.h>
#include <TargetConditionals.h>
#if defined(TARGET_OS_IPHONE) && TARGET_OS_IPHONE
#include <mach/vm_map.h>
#define mach_vm_address_t vm_address_t
#define mach_vm_remap vm_remap
#else
#include <mach/mach_vm.h>
#endif
#endif

#ifdef _WIN32
#include <os/wine.h>
#include <cstdlib>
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

    // Windows maps only A and C (see MapSectionViews).
    bool s_hasEView = true;

    void CheckPhysicalAlias(uint8_t* base)
    {
        auto* a = reinterpret_cast<volatile uint32_t*>(base + 0xA0000000);
        auto* c = reinterpret_cast<volatile uint32_t*>(base + 0xC0000000);
        auto* e = reinterpret_cast<volatile uint32_t*>(base + 0xE0000000);
        a[kPage / sizeof(uint32_t)] = 0xA11A5100u;
        const bool aliasC = c[kPage / sizeof(uint32_t)] == 0xA11A5100u;
        if (s_hasEView)
        {
            const bool aliasE = e[0] == 0xA11A5100u;
            a[0] = 0xA11A5101u;
            const bool eSkipsFirstPage = e[0] != 0xA11A5101u;
            fprintf(stderr, "[Memory] physical views: A=C %s, A+4KiB=E %s, E skips physical 0 %s\n",
                aliasC ? "yes" : "NO", aliasE ? "yes" : "NO", eSkipsFirstPage ? "yes" : "NO");
        }
        else
        {
            fprintf(stderr, "[Memory] physical views: A=C %s, E not mapped\n", aliasC ? "yes" : "NO");
        }
        a[0] = 0;
        a[kPage / sizeof(uint32_t)] = 0;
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

    using MapViewOfFile3Fn = void* (WINAPI*)(HANDLE, HANDLE, void*, ULONG64, SIZE_T, ULONG, ULONG, void*, ULONG);

    // A and C are two views of one pagefile-backed section. E cannot be one: a view's base and
    // section offset must be multiples of 64 KB, and E is shifted by 4 KB. AWE cannot help
    // either (Windows maps a physical page at one address at a time; the second
    // MapUserPhysicalPages fails with 487). GTA IV never touches E (issue #82: trapped for a
    // whole replay, no access), so its 512 MB stay reserved and inaccessible, and an access is
    // reported (OnEViewAccess) instead of reading the wrong page.
    uint8_t* MapSectionViews()
    {
        VirtualAlloc2Fn alloc2 = LoadVirtualAlloc2();
        auto map3 = reinterpret_cast<MapViewOfFile3Fn>(GetProcAddress(GetModuleHandleW(L"kernelbase.dll"), "MapViewOfFile3"));
        if (alloc2 == nullptr || map3 == nullptr)
        {
            fprintf(stderr, "[Memory] VirtualAlloc2/MapViewOfFile3 are not available (Windows 10 1803 or newer)\n");
            return nullptr;
        }

        uint8_t* region = static_cast<uint8_t*>(alloc2(nullptr, reinterpret_cast<void*>(0x100000000ull), PPC_MEMORY_SIZE,
            MEM_RESERVE | MEM_RESERVE_PLACEHOLDER, PAGE_NOACCESS, nullptr, 0));
        if (region == nullptr)
            region = static_cast<uint8_t*>(alloc2(nullptr, nullptr, PPC_MEMORY_SIZE,
                MEM_RESERVE | MEM_RESERVE_PLACEHOLDER, PAGE_NOACCESS, nullptr, 0));
        if (region == nullptr)
        {
            fprintf(stderr, "[Memory] failed to reserve guest memory (%lu)\n", GetLastError());
            return nullptr;
        }

        // Split the placeholder into [0, A), A, C and E; E stays a placeholder.
        const bool split = VirtualFree(region, 0xA0000000, MEM_RELEASE | MEM_PRESERVE_PLACEHOLDER)
            && VirtualFree(region + 0xA0000000, kPhysicalSize, MEM_RELEASE | MEM_PRESERVE_PLACEHOLDER)
            && VirtualFree(region + 0xC0000000, kPhysicalSize, MEM_RELEASE | MEM_PRESERVE_PLACEHOLDER);
        HANDLE section = split ? CreateFileMappingW(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0, DWORD(kPhysicalSize), nullptr) : nullptr;
        const bool mapped = section != nullptr
            && alloc2(nullptr, region, 0xA0000000, MEM_RESERVE | MEM_COMMIT | MEM_REPLACE_PLACEHOLDER, PAGE_READWRITE, nullptr, 0) != nullptr
            && map3(section, GetCurrentProcess(), region + 0xA0000000, 0, kPhysicalSize, MEM_REPLACE_PLACEHOLDER, PAGE_READWRITE, nullptr, 0) != nullptr
            && map3(section, GetCurrentProcess(), region + 0xC0000000, 0, kPhysicalSize, MEM_REPLACE_PLACEHOLDER, PAGE_READWRITE, nullptr, 0) != nullptr;
        if (!mapped)
        {
            fprintf(stderr, "[Memory] failed to map the physical views (%lu)\n", GetLastError());
            // The address space stays reserved; the caller falls back to an allocation elsewhere.
            if (section != nullptr)
                CloseHandle(section);
            return nullptr;
        }
        CloseHandle(section); // the views keep it
        s_hasEView = false;
        return region;
    }

    uint8_t* s_eViewBegin;

    LONG CALLBACK OnEViewAccess(EXCEPTION_POINTERS* info)
    {
        const EXCEPTION_RECORD* record = info->ExceptionRecord;
        if (record->ExceptionCode == EXCEPTION_ACCESS_VIOLATION && record->NumberParameters >= 2)
        {
            const auto address = reinterpret_cast<uint8_t*>(record->ExceptionInformation[1]);
            if (address >= s_eViewBegin && address < s_eViewBegin + kPhysicalSize)
            {
                fprintf(stderr, "[Memory] guest touched 0x%08X in the 0xE0000000 physical view, which Windows builds "
                    "do not map (issue #82)\n", uint32_t(address - s_eViewBegin + 0xE0000000));
                fflush(stderr);
            }
        }
        return EXCEPTION_CONTINUE_SEARCH;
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
        base = MapSectionViews();
        if (base != nullptr)
        {
            s_eViewBegin = base + 0xE0000000;
            AddVectoredExceptionHandler(1, OnEViewAccess);
        }
        else
        {
            fprintf(stderr, "[Memory] physical views unavailable; falling back to a single allocation\n");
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
#elif defined(__APPLE__)
    {
        mach_vm_address_t targetAddr = reinterpret_cast<mach_vm_address_t>(base + 0xC0000000);
        const mach_vm_address_t sourceAddr = reinterpret_cast<mach_vm_address_t>(base + 0xA0000000);
        vm_prot_t curProt = VM_PROT_NONE, maxProt = VM_PROT_NONE;
        mach_vm_remap(mach_task_self(), &targetAddr, kPhysicalSize, 0, VM_FLAGS_FIXED | VM_FLAGS_OVERWRITE, mach_task_self(), sourceAddr, FALSE, &curProt, &maxProt, VM_INHERIT_NONE);
        s_hasEView = false;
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
