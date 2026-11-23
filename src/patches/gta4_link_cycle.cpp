// sub_828DC650 follows a chain of 16-bit indices and leaves the loop only when it loads
// 0xFFFF. The hung main thread was in that loop: object 0xA4428250, the array at +112 was
// 0xA4429A80, and the halfword there was 0. Index 0's node is the array base, so the next
// index is 0 again. The same index a second time cannot be a list this scan can finish.

#include <stdafx.h>
#include <cpu/ppc_context.h>
#include <kernel/memory.h>
#include <os/logger.h>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace {
struct ScanState {
    uint32_t generation = 1;
    uint32_t* seen = nullptr;
};

thread_local ScanState g_scan;

void NoteLinkStop(uint32_t obj, uint32_t at, uint32_t index)
{
    static std::atomic<int> s_logs{ 0 };
    if (s_logs.fetch_add(1) >= 20)
        return;
    LOGF_IMPL(Utility, "GuestLink", "stop cycle obj=0x{:08X} at=0x{:08X} index={}", obj, at, index);
    // #region agent log
    const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::system_clock::now().time_since_epoch()).count();
    char line[384];
    std::snprintf(line, sizeof line,
        "{\"sessionId\":\"571f5a\",\"hypothesisId\":\"O\",\"location\":\"gta4_link_cycle.cpp\","
        "\"message\":\"stopped an index chain that repeated\",\"data\":{\"obj\":\"0x%08X\","
        "\"at\":\"0x%08X\",\"index\":%u},\"timestamp\":%lld}\n",
        obj, at, index, static_cast<long long>(ms));
    if (const char* home = std::getenv("HOME"))
    {
        char path[512];
        std::snprintf(path, sizeof path, "%s/.local/share/reliberty/debug/crash-571f5a.ndjson", home);
        if (FILE* f = std::fopen(path, "a"))
        {
            std::fputs(line, f);
            std::fclose(f);
        }
    }
    // #endregion
}
}

void GTA4_ResetLinkScan()
{
    if (g_scan.seen == nullptr)
        g_scan.seen = new uint32_t[65536]();
    if (++g_scan.generation == 0)
    {
        std::memset(g_scan.seen, 0, sizeof(uint32_t) * 65536);
        g_scan.generation = 1;
    }
}

bool GTA4_StopLinkCycle(PPCRegister& r25, PPCRegister& r31)
{
    const uint32_t at = r25.u32;
    if (at < 0x10000 || at >= 0xE0000000u || g_scan.seen == nullptr)
        return false;
    const uint32_t index = ByteSwap(*reinterpret_cast<uint16_t*>(g_memory.base + at));
    if (g_scan.seen[index] == g_scan.generation)
    {
        NoteLinkStop(r31.u32, at, index);
        return true;
    }
    g_scan.seen[index] = g_scan.generation;
    return false;
}
