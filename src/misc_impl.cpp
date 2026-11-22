#include "stdafx.h"
#include <kernel/function.h>
#include <kernel/memory.h>
#include <kernel/xdm.h>
#include <cpu/ppc_context.h>
#include <os/logger.h>

uint32_t QueryPerformanceCounterImpl(LARGE_INTEGER* lpPerformanceCount)
{
    lpPerformanceCount->QuadPart = ByteSwap(std::chrono::steady_clock::now().time_since_epoch().count());
    return TRUE;
}

uint32_t QueryPerformanceFrequencyImpl(LARGE_INTEGER* lpFrequency)
{
    constexpr auto Frequency = std::chrono::steady_clock::period::den / std::chrono::steady_clock::period::num;
    lpFrequency->QuadPart = ByteSwap(Frequency);
    return TRUE;
}

uint32_t GetTickCountImpl()
{
    return uint32_t(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count());
}

void GlobalMemoryStatusImpl(XLPMEMORYSTATUS lpMemoryStatus)
{
    lpMemoryStatus->dwLength = sizeof(XMEMORYSTATUS);
    lpMemoryStatus->dwMemoryLoad = 0;
    lpMemoryStatus->dwTotalPhys = 0x20000000;
    lpMemoryStatus->dwAvailPhys = 0x20000000;
    lpMemoryStatus->dwTotalPageFile = 0x20000000;
    lpMemoryStatus->dwAvailPageFile = 0x20000000;
    lpMemoryStatus->dwTotalVirtual = 0x20000000;
    lpMemoryStatus->dwAvailVirtual = 0x20000000;
}

#ifndef _WIN32
int memcpy_s(void* dest, size_t dest_size, const void* src, size_t count) {
    if (dest == nullptr || src == nullptr) {
        return EINVAL;
    }
    if (dest_size < count) {
        return ERANGE;
    }

    memcpy(dest, src, count);
    return 0;
}
#endif

GUEST_FUNCTION_HOOK(sub_826DF680, memcpy);
// GUEST_FUNCTION_HOOK(sub_831CCB98, memcpy);
// GUEST_FUNCTION_HOOK(sub_831CEAE0, memcpy);
// GUEST_FUNCTION_HOOK(sub_831CEE04, memcpy);
// GUEST_FUNCTION_HOOK(sub_831CF2D0, memcpy);
// GUEST_FUNCTION_HOOK(sub_831CF660, memcpy);
// GUEST_FUNCTION_HOOK(sub_826DFAA0, memcpy);
GUEST_FUNCTION_HOOK(sub_826DE940, memmove);
// #region agent log
extern void AgentNoteMemset(uint32_t guest, uint32_t size, uint32_t lr);
static void GuestMemset(void* dest, int value, size_t size)
{
    if (dest != nullptr && (value & 0xFF) == 0xDD && size > 0 && g_memory.IsInMemoryRange(dest))
    {
        const uint32_t lr = g_ppcContext ? uint32_t(g_ppcContext->lr) : 0;
        AgentNoteMemset(g_memory.MapVirtual(dest), size > 0xFFFFFFFFu ? 0xFFFFFFFFu : uint32_t(size), lr);
    }
    memset(dest, value, size);
}
// #endregion
GUEST_FUNCTION_HOOK(sub_826DFD40, GuestMemset);
GUEST_FUNCTION_HOOK(sub_826DEA00, memcpy_s);
// GUEST_FUNCTION_HOOK(sub_831CCAA0, memset);

#ifdef _WIN32
GUEST_FUNCTION_HOOK(sub_82537770, OutputDebugStringA);
#else
GUEST_FUNCTION_STUB(sub_82537770);
#endif

GUEST_FUNCTION_HOOK(sub_826FCE58, QueryPerformanceCounterImpl); // replaced
GUEST_FUNCTION_HOOK(sub_826FC3C8, QueryPerformanceFrequencyImpl); // repalced
GUEST_FUNCTION_HOOK(sub_826FD790, GetTickCountImpl); // replaced

// GUEST_FUNCTION_HOOK(sub_82BD4BC0, GlobalMemoryStatusImpl);

// sprintf
// PPC_FUNC(sub_82BD4AE8)
// {
//     sub_831B1630(ctx, base);
// }
