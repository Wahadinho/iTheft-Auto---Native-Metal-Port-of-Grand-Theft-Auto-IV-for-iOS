// Streaming request timing (issue #34). The game's file streamer queues requests of 1556 bytes
// (sub_827DEAF8 builds one and returns its id or -1; sub_827DE7B0 copies it into the reader's ring
// of 16 at 0x83101BA0 + device * 24944, which refuses a 16th): +0 file handle, +4 up to 128 chunks
// of 12 bytes, +1540 chunk count, +1548 completion callback, +1552 its argument. The reader thread
// (sub_827DE858) takes one at a time and runs it with sub_827DE1C0 (reads, then the callback).
// The usual callback (sub_82642308) signals the event at +12 of its argument: an entry of the
// streaming engine's ring of 8 (engine +12564, +36 head, +40 count). The main thread's
// sub_826430B0 takes finished entries off that ring in order, each through sub_82642F28 (the data
// becomes usable), until 8 ms (timebase at 49.875 MHz) have passed in that frame; sub_82643000
// drains the ring completely, polling with Sleep(10).
// RELIBERTY_STREAM_TRACE: per request the time queued -> read start -> read done (callback
// returned) -> processed by the main thread, one `[StreamTrace]` summary line per second (counts,
// averages and maxima of each step, the callbacks used, the processor's calls and their time); with
// `=all` also one line per request.

#include <stdafx.h>
#include <cpu/ppc_context.h>
#include <kernel/memory.h>
#include <os/logger.h>
#include <SDL3/SDL.h>
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <map>
#include <mutex>
#include <unordered_map>
#include <vector>

namespace
{
    using Clock = std::chrono::steady_clock;

    int TraceMode()
    {
        static const int mode = []
        {
            const char* v = Debug::Get("STREAM_TRACE");
            return v == nullptr ? 0 : (strcmp(v, "all") == 0 ? 2 : 1);
        }();
        return mode;
    }

    uint32_t GuestU32(uint32_t address)
    {
        return ByteSwap(*reinterpret_cast<const uint32_t*>(g_memory.base + address));
    }

    double Ms(Clock::duration d)
    {
        return std::chrono::duration<double, std::milli>(d).count();
    }

    struct Pending
    {
        Clock::time_point queued{}, done{};
        uint32_t bytes = 0;
        bool read = false;
    };

    struct Stat
    {
        uint32_t n = 0;
        double sum = 0, max = 0;
        void Add(double v) { ++n; sum += v; max = std::max(max, v); }
        std::string Text() const { return fmt::format("{:.1f}/{:.1f}", n != 0 ? sum / n : 0.0, max); }
    };

    struct Second
    {
        uint64_t second = 0;
        uint32_t queued = 0, refused = 0, done = 0, processed = 0;
        Stat wait, read, toProcess, total;
        uint32_t frames = 0, framesBusy = 0;
        Stat frameTime;
        std::map<uint32_t, uint32_t> callbacks;
    };

    std::mutex g_lock;
    std::unordered_map<uint64_t, Pending> g_pending; // (callback << 32 | argument)
    Second g_second;

    void Flush(uint64_t second)
    {
        if (second == g_second.second)
            return;
        if (g_second.queued != 0 || g_second.done != 0)
        {
            std::string callbacks;
            for (const auto& [cb, n] : g_second.callbacks)
                callbacks += fmt::format(" {:08X}:{}", cb, n);
            LOGF_IMPL(Utility, "StreamTrace", "t{} queued {} refused {} read {} processed {}, ms avg/max: wait for reader {} read {} read->processed {} total {}, processor frames {} with work {} time {}, in flight {}, callbacks{}",
                g_second.second * 1000, g_second.queued, g_second.refused, g_second.done, g_second.processed, g_second.wait.Text(),
                g_second.read.Text(), g_second.toProcess.Text(), g_second.total.Text(), g_second.frames, g_second.framesBusy,
                g_second.frameTime.Text(), g_pending.size(), callbacks);
        }
        g_second = {};
        g_second.second = second;
    }
}

extern "C" PPC_FUNC(__imp__sub_827DEAF8);
PPC_FUNC(sub_827DEAF8)
{
    if (TraceMode() == 0)
    {
        __imp__sub_827DEAF8(ctx, base);
        return;
    }
    const uint32_t chunks = ctx.r4.u32, count = ctx.r5.u32, callback = ctx.r7.u32, argument = ctx.r8.u32;
    uint32_t bytes = 0;
    for (uint32_t i = 0; i < count && i < 128; i++)
        bytes += GuestU32(chunks + i * 12 + 8);
    const auto now = Clock::now();
    __imp__sub_827DEAF8(ctx, base);
    const bool refused = int32_t(ctx.r3.u32) == -1;
    std::lock_guard lock(g_lock);
    Flush(SDL_GetTicks() / 1000);
    if (refused)
    {
        ++g_second.refused;
        return;
    }
    ++g_second.queued;
    g_pending[(uint64_t(callback) << 32) | argument] = { now, {}, bytes };
    if (TraceMode() == 2)
        LOGF_IMPL(Utility, "StreamTrace", "queue t{} cb {:08X} arg {:08X} {} KB in {} chunks, id {}", SDL_GetTicks(), callback, argument, bytes >> 10, count, int32_t(ctx.r3.u32));
}

extern "C" PPC_FUNC(__imp__sub_827DE1C0);
PPC_FUNC(sub_827DE1C0)
{
    if (TraceMode() == 0)
    {
        __imp__sub_827DE1C0(ctx, base);
        return;
    }
    const uint32_t entry = ctx.r3.u32;
    const uint32_t callback = GuestU32(entry + 1548), argument = GuestU32(entry + 1552);
    const uint64_t key = (uint64_t(callback) << 32) | argument;
    const auto started = Clock::now();
    __imp__sub_827DE1C0(ctx, base);
    const auto done = Clock::now();
    std::lock_guard lock(g_lock);
    Flush(SDL_GetTicks() / 1000);
    ++g_second.done;
    ++g_second.callbacks[callback];
    const double read = Ms(done - started);
    g_second.read.Add(read);
    if (auto it = g_pending.find(key); it != g_pending.end())
    {
        const double wait = Ms(started - it->second.queued);
        g_second.wait.Add(wait);
        if (TraceMode() == 2)
            LOGF_IMPL(Utility, "StreamTrace", "read t{} cb {:08X} arg {:08X} {} KB waited {:.1f} ms read {:.2f} ms", SDL_GetTicks(), callback, argument,
                it->second.bytes >> 10, wait, read);
        if (callback == 0x82642308)
        {
            it->second.read = true;
            it->second.done = done;
        }
        else
            g_pending.erase(it);
    }
}

// The main thread making one finished entry usable: r4 = the entry (the callback's argument).
extern "C" PPC_FUNC(__imp__sub_82642F28);
PPC_FUNC(sub_82642F28)
{
    if (TraceMode() == 0)
    {
        __imp__sub_82642F28(ctx, base);
        return;
    }
    const uint32_t entry = ctx.r4.u32;
    __imp__sub_82642F28(ctx, base);
    const auto now = Clock::now();
    std::lock_guard lock(g_lock);
    Flush(SDL_GetTicks() / 1000);
    ++g_second.processed;
    if (auto it = g_pending.find((uint64_t(0x82642308) << 32) | entry); it != g_pending.end())
    {
        const double toProcess = it->second.read ? Ms(now - it->second.done) : -1.0;
        const double total = Ms(now - it->second.queued);
        if (toProcess >= 0)
            g_second.toProcess.Add(toProcess);
        g_second.total.Add(total);
        if (TraceMode() == 2)
            LOGF_IMPL(Utility, "StreamTrace", "processed t{} arg {:08X} {} KB read->processed {:.1f} ms total {:.1f} ms", SDL_GetTicks(), entry,
                it->second.bytes >> 10, toProcess, total);
        g_pending.erase(it);
    }
}

// The per-frame processor (returns after its 8 ms budget or when the head entry is not read yet).
extern "C" PPC_FUNC(__imp__sub_826430B0);
PPC_FUNC(sub_826430B0)
{
    if (TraceMode() == 0)
    {
        __imp__sub_826430B0(ctx, base);
        return;
    }
    uint32_t before = 0;
    {
        std::lock_guard lock(g_lock);
        before = g_second.processed;
    }
    const auto start = Clock::now();
    __imp__sub_826430B0(ctx, base);
    const double time = Ms(Clock::now() - start);
    std::lock_guard lock(g_lock);
    Flush(SDL_GetTicks() / 1000);
    ++g_second.frames;
    if (g_second.processed != before)
    {
        ++g_second.framesBusy;
        g_second.frameTime.Add(time);
    }
}
