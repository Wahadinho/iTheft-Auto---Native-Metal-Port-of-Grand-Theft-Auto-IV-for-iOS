// Request models earlier (issue #63). The range test sub_824E1F48 requests the model of a placed
// entity once the focus point (r3, kept in r29) is within the entity's distance (entity +80, the
// model's IDE distance) plus 20 m. The 20 m is f31, loaded from 0x82001480 at the top of the
// function; that constant is shared by ~240 other loads, so a mid-function hook after the load
// (recomp/config/gta4.toml, 0x824E1F84) replaces f31 instead. Streaming itself is idle while
// driving (a request is usable about a frame after it is queued), but at 25 m/s 20 m is under a
// second of lead, and a building's fade-in (~2 s) only starts once its model is in, so it ends
// close to the camera.
//
// Experiments (dev builds), off by default:
//   RELIBERTY_STREAM_AHEAD=<metres>[,<seconds>]   margin = 20 m + metres + focus speed x seconds
//   live file stream_ahead: the same text ("0" restores the game's 20 m), looked at twice a second
// The focus speed is measured over 100 ms steps and smoothed; jumps (teleports) are ignored.

#include <stdafx.h>
#include <cpu/ppc_context.h>
#include <kernel/memory.h>
#include <os/logger.h>
#include <SDL3/SDL.h>
#include <algorithm>
#include <atomic>
#include <bit>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <string>
#include <unordered_map>

// The margin the last range test used (read by the trace's in-range count).
std::atomic<float> g_streamAheadMargin{ 20.0f };

namespace
{
    constexpr float kGameMargin = 20.0f;
    constexpr float kMaxSpeed = 80.0f;   // m/s; faster steps are teleports or camera cuts
    constexpr uint64_t kStepMs = 100;

    std::atomic<float> g_extra{ 0.0f };     // metres
    std::atomic<float> g_seconds{ 0.0f };   // lead time at the focus speed

    void Parse(const char* text)
    {
        float extra = 0.0f, seconds = 0.0f;
        if (text != nullptr)
        {
            extra = float(atof(text));
            if (const char* comma = strchr(text, ','); comma != nullptr)
                seconds = float(atof(comma + 1));
        }
        g_extra = std::clamp(std::isfinite(extra) ? extra : 0.0f, 0.0f, 1000.0f);
        g_seconds = std::clamp(std::isfinite(seconds) ? seconds : 0.0f, 0.0f, 30.0f);
    }

    struct Focus
    {
        float x = 0, y = 0, z = 0;
        uint64_t time = 0;
        float speed = 0;
    };

    std::mutex g_lock;
    std::unordered_map<uint32_t, Focus> g_focus;

    float GuestF32(uint32_t address)
    {
        return std::bit_cast<float>(ByteSwap(*reinterpret_cast<const uint32_t*>(g_memory.base + address)));
    }

    void PollLive(uint64_t now)
    {
        static uint64_t s_next = 0;
        if (now < s_next)
            return;
        s_next = now + 500;
        std::error_code ec;
        const auto path = Debug::Live("stream_ahead");
        if (!std::filesystem::exists(path, ec))
            return;
        std::string text;
        std::getline(std::ifstream(path), text);
        std::filesystem::remove(path, ec);
        Parse(text.c_str());
        LOGF_IMPL(Utility, "StreamAhead", "live: +{:g} m + {:g} s x speed", g_extra.load(), g_seconds.load());
    }
}

void GTA4_StreamAheadMargin(PPCRegister& r29, PPCRegister& f31)
{
    static const bool s_init = []
    {
        Parse(Debug::Get("STREAM_AHEAD"));
        if (g_extra != 0.0f || g_seconds != 0.0f)
            LOGF_IMPL(Utility, "StreamAhead", "request margin 20 m +{:g} m + {:g} s x speed", g_extra.load(), g_seconds.load());
        return true;
    }();
    (void)s_init;
    if (!Debug::kEnabled)
        return;

    const uint64_t now = SDL_GetTicks();
    float margin = float(f31.f64), speed = 0.0f;
    {
        std::lock_guard lock(g_lock);
        PollLive(now);
        const float extra = g_extra, seconds = g_seconds;
        if ((extra == 0.0f && seconds == 0.0f) || margin != kGameMargin || r29.u32 < 0x10000)
        {
            g_streamAheadMargin = margin;
            return;
        }
        Focus& focus = g_focus[r29.u32];
        if (now - focus.time >= kStepMs)
        {
            const float x = GuestF32(r29.u32), y = GuestF32(r29.u32 + 4), z = GuestF32(r29.u32 + 8);
            const float dx = x - focus.x, dy = y - focus.y, dz = z - focus.z;
            const float speed = std::sqrt(dx * dx + dy * dy + dz * dz) * 1000.0f / float(now - focus.time);
            // A gap of a second or more (the focus was not tested, a pause) restarts the measurement.
            if (focus.time != 0 && now - focus.time < 1000 && std::isfinite(speed) && speed <= kMaxSpeed)
                focus.speed += (speed - focus.speed) * 0.3f;
            focus.x = x, focus.y = y, focus.z = z;
            focus.time = now;
        }
        speed = focus.speed;
        margin = kGameMargin + extra + speed * seconds;
    }
    f31.f64 = double(margin);
    g_streamAheadMargin = margin;

    static uint64_t s_logged = 0;
    static const bool s_trace = Debug::Get("STREAM_TRACE") != nullptr;
    if (s_trace && now / 1000 != s_logged)
    {
        s_logged = now / 1000;
        LOGF_IMPL(Utility, "StreamAhead", "t{} focus 0x{:08X}: speed {:.1f} m/s, margin {:.0f} m", now, r29.u32, speed, margin);
    }
}
