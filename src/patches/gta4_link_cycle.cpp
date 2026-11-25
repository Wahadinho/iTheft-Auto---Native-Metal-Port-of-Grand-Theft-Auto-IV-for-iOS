// sub_828DC650 follows a chain of 16-bit indices and leaves the loop only when it loads
// 0xFFFF. The hung main thread was in that loop: object 0xA4428250, the array at +112 was
// 0xA4429A80, and the halfword there was 0. Index 0's node is the array base, so the next
// index is 0 again. The same index a second time cannot be a list this scan can finish, so the
// scan leaves on the end-marker path (0x828DC914). sub_828DC5A0 walks the same kind of chain
// and has its own guard in gta4_draw_distance.cpp (issue #21); DRAWDIST_NO_CHAIN_GUARD turns
// off both.

#include <stdafx.h>
#include <cpu/ppc_context.h>
#include <kernel/memory.h>
#include <os/logger.h>
#include <user/config.h>
#include <atomic>
#include <cstdint>
#include <cstring>

namespace
{
    struct ScanState
    {
        uint32_t generation = 1;
        uint32_t* seen = nullptr;
    };

    thread_local ScanState g_scan;

    bool Enabled()
    {
        static const bool enabled = Debug::Get("DRAWDIST_NO_CHAIN_GUARD") == nullptr;
        return enabled;
    }
}

void GTA4_ResetLinkScan()
{
    if (!Enabled())
        return;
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
    if (g_scan.seen == nullptr || at < 0x10000 || at >= 0xE0000000u)
        return false;
    const uint32_t index = ByteSwap(*reinterpret_cast<const uint16_t*>(g_memory.base + at));
    if (g_scan.seen[index] == g_scan.generation)
    {
        static std::atomic<int> s_logs{ 0 };
        if (s_logs.fetch_add(1) < 20)
            LOGF_IMPL(Utility, "DrawDistance", "link chain stop obj=0x{:08X} at=0x{:08X} index=0x{:X}", r31.u32, at, index);
        return true;
    }
    g_scan.seen[index] = g_scan.generation;
    return false;
}
