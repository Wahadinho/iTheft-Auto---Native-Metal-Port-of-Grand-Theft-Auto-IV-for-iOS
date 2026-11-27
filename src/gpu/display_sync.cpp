#include <stdafx.h>
#include "display_sync.h"

#include <debugging/debug_options.h>
#include <os/logger.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <deque>
#include <fstream>
#include <mutex>
#include <string>
#include <thread>

namespace DisplaySync
{
namespace
{
    enum class Mode { Off, Rate, Full };
    constexpr const char* kModeNames[] = { "off", "rate", "full" };

    constexpr int64_t kMs = 1'000'000;
    constexpr int64_t kGameFrame = 1'000'000'000 / 60;
    // Presents are released this long after a refresh (as present wait sees it), so they reach
    // the compositor early in the refresh before the one they are meant for. The vblank comes
    // just after the release: the game has a whole frame until the next release.
    constexpr int64_t kReleaseOffset = 1 * kMs;
    constexpr int64_t kVblankOffset = kReleaseOffset + kMs / 2;

    std::atomic<Mode> g_mode{ Mode::Full };
    std::atomic<int64_t> g_refresh{ 0 };  // ns per refresh, 0 = unknown

    // A refresh time (steady_clock ns, modulo the refresh) as present wait reports it.
    std::atomic<int64_t> g_phase{ 0 };
    std::atomic<bool> g_phaseKnown{ false };

    struct Pending
    {
        uint64_t id;
        int64_t presented;
    };

    std::mutex g_mutex;  // everything below
    std::deque<Pending> g_pending;
    std::function<int(uint64_t)> g_poll;
    bool g_watcherStarted = false;
    int64_t g_lastShown = 0;
    uint32_t g_samples = 0;
    uint32_t g_shown[5]{};  // frames by refreshes on screen: 0 (replaced), 1, 2, 3, 4+
    int64_t g_holdNs = 0;
    uint32_t g_holds = 0;

    int64_t g_lastRelease = 0;  // present thread only

    int64_t Now()
    {
        return std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
    }

    int64_t Mod(int64_t value, int64_t m)
    {
        value %= m;
        return value < 0 ? value + m : value;
    }

    // Signed distance in (-m/2, m/2].
    int64_t Wrap(int64_t value, int64_t m)
    {
        value = Mod(value, m);
        return value > m / 2 ? value - m : value;
    }

    // Vblank period: the whole number of refreshes closest to 1/60 s, or 0 when the display is
    // not within 1% of a multiple of 60 Hz (144 Hz: 60 fps cannot be even there, keep 60.000).
    int64_t FramePeriod(int64_t refresh)
    {
        if (refresh <= 0)
            return 0;
        const int64_t n = std::llround(double(kGameFrame) / double(refresh));
        if (n < 1 || std::abs(n * refresh - kGameFrame) > kGameFrame / 100)
            return 0;
        return n * refresh;
    }

    void SleepUntil(int64_t ns)
    {
        std::this_thread::sleep_until(std::chrono::steady_clock::time_point(std::chrono::nanoseconds(ns)));
    }

    // A present reached the screen at `t` (watcher thread, g_mutex held).
    void OnShown(int64_t t)
    {
        const int64_t refresh = g_refresh.load();
        if (refresh == 0)
            return;

        if (g_lastShown != 0)
            g_shown[std::min<int64_t>(std::llround(double(t - g_lastShown) / double(refresh)), 4)]++;
        g_lastShown = t;

        // The reports come after the refresh, late by a varying amount: follow the earliest ones
        // quickly and the late ones slowly.
        const int64_t sample = Mod(t, refresh);
        if (g_samples == 0)
        {
            g_phase = sample;
        }
        else
        {
            const int64_t error = Wrap(sample - g_phase.load(), refresh);
            g_phase = Mod(g_phase.load() + (error < 0 ? error / 4 : error / 32), refresh);
        }
        if (++g_samples >= 30)
            g_phaseKnown = true;
    }

    void ReadMode()
    {
        if (!Debug::kEnabled)
            return;

        std::ifstream file(Debug::Live("display_sync"));
        std::string word;
        if (!(file >> word))
            return;

        for (int i = 0; i < 3; i++)
        {
            if (word == kModeNames[i] && g_mode.exchange(Mode(i)) != Mode(i))
                LOGF_IMPL(Utility, "DisplaySync", "mode {}", word);
        }
    }

    void LogStats()
    {
        std::lock_guard lock(g_mutex);
        const int64_t refresh = g_refresh.load();
        const int64_t period = FramePeriod(refresh);
        LOGF_IMPL(Utility, "DisplaySync", "mode {} refresh {:.3f} Hz, vblank {:.3f} ms, phase {} | shown for 0/1/2/3/4+ refreshes: {} {} {} {} {} | hold {:.2f} ms avg over {}",
            kModeNames[int(g_mode.load())], refresh ? 1e9 / double(refresh) : 0.0, (period ? period : kGameFrame) / 1e6,
            g_phaseKnown ? fmt::format("{:.2f} ms", g_phase.load() / 1e6) : std::string("unknown"),
            g_shown[0], g_shown[1], g_shown[2], g_shown[3], g_shown[4], g_holds ? g_holdNs / 1e6 / g_holds : 0.0, g_holds);
        std::fill(std::begin(g_shown), std::end(g_shown), 0u);
        g_holdNs = 0;
        g_holds = 0;
    }

    void WatcherThread()
    {
        int64_t nextMode = 0, nextLog = Now() + 5'000 * kMs;
        while (true)
        {
            const int64_t now = Now();
            if (now >= nextMode)
            {
                ReadMode();
                nextMode = now + 1'000 * kMs;
            }
            if (now >= nextLog)
            {
                LogStats();
                nextLog = now + 5'000 * kMs;
            }

            Pending pending;
            std::function<int(uint64_t)> poll;
            {
                std::lock_guard lock(g_mutex);
                if (!g_pending.empty())
                {
                    pending = g_pending.front();
                    poll = g_poll;
                }
            }
            if (!poll)
            {
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
                continue;
            }

            const int result = poll(pending.id);
            const int64_t t = Now();
            if (result == 0 && t - pending.presented < 250 * kMs)
            {
                std::this_thread::sleep_for(std::chrono::microseconds(200));
                continue;
            }

            std::lock_guard lock(g_mutex);
            if (!g_pending.empty() && g_pending.front().id == pending.id)
                g_pending.pop_front();
            if (result > 0)
                OnShown(t);
        }
    }
}

void SetRefreshRate(double hz, const char* source)
{
    const int64_t refresh = hz > 0 ? std::llround(1e9 / hz) : 0;
    if (g_refresh.exchange(refresh) != refresh)
    {
        g_phaseKnown = false;
        std::lock_guard lock(g_mutex);
        g_samples = 0;
        g_lastShown = 0;
        LOGF_IMPL(Utility, "DisplaySync", "refresh {:.3f} Hz ({}), vblank {}", hz, source,
            FramePeriod(refresh) ? fmt::format("{:.3f} ms", FramePeriod(refresh) / 1e6) : std::string("60.000 Hz (not a multiple of 60)"));
    }
}

int64_t NextVblank(int64_t previous)
{
    const int64_t now = Now();
    const int64_t refresh = g_refresh.load();
    const int64_t period = g_mode != Mode::Off ? FramePeriod(refresh) : 0;
    if (period == 0)
        return std::max(previous + kGameFrame, now - kGameFrame);

    int64_t next = std::max(previous + period, now - period);
    if (g_mode == Mode::Full && g_phaseKnown)
        next += std::clamp(Wrap(g_phase.load() + kVblankOffset - next, refresh) / 8, -kMs / 4, kMs / 4);
    return next;
}

void BeforePresent(bool vsync)
{
    const int64_t refresh = g_refresh.load();
    const int64_t period = FramePeriod(refresh);
    if (g_mode != Mode::Full || !vsync || period == 0 || !g_phaseKnown)
    {
        g_lastRelease = 0;
        return;
    }

    // The first release point (a refresh + kReleaseOffset) at least half a refresh short of a
    // frame after the previous release: each frame goes out a whole frame after the last.
    const int64_t now = Now();
    const int64_t earliest = std::max(now, g_lastRelease + period - refresh / 2);
    const int64_t release = earliest + Mod(g_phase.load() + kReleaseOffset - earliest, refresh);
    SleepUntil(release);
    g_lastRelease = release;

    std::lock_guard lock(g_mutex);
    g_holdNs += release - now;
    g_holds++;
}

void AfterPresent(uint64_t presentId, std::function<int(uint64_t)> poll)
{
    std::lock_guard lock(g_mutex);
    g_poll = std::move(poll);
    g_pending.push_back({ presentId, Now() });
    if (g_pending.size() > 16)
        g_pending.pop_front();
    if (!g_watcherStarted)
    {
        g_watcherStarted = true;
        std::thread(WatcherThread).detach();
    }
}

void Reset()
{
    std::lock_guard lock(g_mutex);
    g_pending.clear();
    g_lastShown = 0;
}
}
