#include "game_menu_settings.h"

#include <atomic>
#include <chrono>
#include <cmath>
#include <string>
#include <kernel/memory.h>
#include <gpu/video.h>
#include <os/logger.h>
#include <ui/game_window.h>
#include <user/config.h>
#include <debugging/debug_options.h>

namespace
{
    // Slots: setting ids the 360 single player menu never shows and no game code accesses directly
    // (checked in the recompiled code for prefs[id] accesses; the game's apply function
    // sub_82250378 ignores them or is out of range). Not every such slot is free: the game keeps
    // writing PREF_MUSIC_VOLUME_IN_MP (24) through computed indices and sets PREF_HDR (62) after
    // loading; dev builds log any slot the game changes (see Poll).
    constexpr GameMenuSettings::Row kRows[] =
    {
        { "RL_DISPMODE", "Display mode",      "PREF_MAP_LEGEND",         22, "MENU_DISPLAY_EXTRA_0", 2 },
        { "RL_RENDRES",  "Render resolution", "PREF_FRAME_LIMITER",      26, "MENU_DISPLAY_EXTRA_1", 4 },
        { "RL_ASPECT",   "Aspect ratio",      "PREF_NETWORK_GAME_PARAM_4", 40, "MENU_DISPLAY_EXTRA_2", 2 },
        { "RL_VSYNC",    "VSync",             "PREF_NETWORK_GAME_PARAM_3", 39, "MENU_DISPLAY_ON_OFF", 2 },
        { "RL_FPSLIM",   "Frame limit",       "PREF_DISPLAY_BLIPS",      65, "MENU_DISPLAY_EXTRA_3", 2 },
        { "RL_TEXFILT",  "Anisotropic filtering", "PREF_BASS",               28, "MENU_DISPLAY_EXTRA_4", 5 },
        // Applied when IDE files load, so the label says a restart is required. PREF_NETWORK_GAME_PARAM_5
        // is the same kind of unused multiplayer slot as 39 and 40; sub_82250378 ignores it.
        { "RL_DRAWDIST", "Draw distance (needs restart)", "PREF_NETWORK_GAME_PARAM_5", 41, "MENU_DISPLAY_EXTRA_5", 2 },
        // Mouse look (patches/gta4_controls.cpp). PREF_NETWORK_GAME_PARAM_6 is another unused multiplayer
        // slot; the game's own PREF_INVERT_MOUSE is only read by a script command on the 360. (On the
        // Controls tab these rows would run into the controller diagram.)
        { "RL_MSENS",    "Mouse sensitivity", "PREF_NETWORK_GAME_PARAM_6", 42, "MENU_DISPLAY_SLIDERBAR", 11 },
        { "RL_MINV",     "Invert mouse",      "PREF_INVERT_MOUSE",         6,  "MENU_DISPLAY_ON_OFF", 2 },
        // Native gyro aim (hid/gyro.cpp), in multiplayer episode slots the single player game does
        // not access.
        { "RL_GYRO",     "Gyro aim",          "PREF_EPISODIC_GAMEMODE_0",  77, "MENU_DISPLAY_ON_OFF", 2 },
        { "RL_GSENS",    "Gyro sensitivity",  "PREF_EPISODIC_GAMEMODE_1",  78, "MENU_DISPLAY_SLIDERBAR", 11 },
        // Resource heap and streaming budget (patches/gta4_streaming_heap.cpp), set up at start.
        { "RL_STREAM",   "Streaming memory (needs restart)", "PREF_EPISODIC_GAMEMODE_2", 79, "MENU_DISPLAY_EXTRA_6", 3 },
        // Anti-aliasing of the rendered scene (XenosBridge temporal AA, issue #47). Off / the
        // game's own edge blend / temporal / both, so the two can be compared live. Another
        // episodic slot the single player game does not access.
        { "RL_ANTIALIAS", "Anti-aliasing", "PREF_EPISODIC_GAMEMODE_3", 80, "MENU_DISPLAY_EXTRA_7", 4 },
        // Sun shadow map size (issue #48). PREF_EPISODIC_GAMEMODE_4 is the next unused episodic slot.
        { "RL_SHADOW", "Shadow map", "PREF_EPISODIC_GAMEMODE_4", 81, "MENU_DISPLAY_EXTRA_8", 3 },
    };

    constexpr const char* kDisplayModes[] = { "RL_FULLSCR", "RL_WINDOWED" };
    // Render resolutions (host images of the game's 1280x720 EDRAM, see XenosBridge). The menu
    // only offers those that fit the screen in pixels (not DPI-scaled screen coordinates), plus
    // the one from the configuration when launching (the screen may have been larger then), so
    // the setting stays visible.
    struct Resolution { int width, height; float scale; const char* key; };
    constexpr Resolution kResolutions[] =
    {
        { 1280, 720,  1.0f, "RL_R720" },
        { 1920, 1080, 1.5f, "RL_R1080" },
        { 2560, 1440, 2.0f, "RL_R1440" },
        { 3840, 2160, 3.0f, "RL_R2160" },
    };
    constexpr uint32_t kResolutionRow = 1;
    constexpr uint32_t kResolutionList = 1;
    constexpr const char* kAspects[] = { "RL_KEEP169", "RL_STRETCH" };
    // The game runs at most at the vblank rate (60 Hz), so there is nothing above 60 to offer.
    constexpr const char* kFrameLimits[] = { "RL_FPS30", "RL_FPS60" };
    constexpr const char* kFilters[] = { "MO_OFF", "RL_ANISO2", "RL_ANISO4", "RL_ANISO8", "RL_ANISO16" };
    // 4x and 8x are not offered: long 8x sessions fell through the map and hung (issue #21).
    constexpr const char* kDrawDistances[] = { "RL_DD1", "RL_DD2" };
    constexpr const char* kStreamingMemory[] = { "RL_SMCON", "RL_SM40", "RL_SM52" };
    // Off (the game's own MO_OFF, so its translations are reused) / GTA IV's own edge blend (the
    // default) / temporal only / temporal on top of the edge blend: rows 1 and 2 are the pure pair
    // for a live comparison (issue #47). The texts are short on purpose: they are appended to
    // every text/*.gxt of common.rpf, and the tightest slot (spanish.gxt) has only a few dozen
    // bytes of padding left.
    constexpr const char* kAntiAliasing[] = { "MO_OFF", "RL_AA1", "RL_AA2", "RL_AA3" };
    // Native is the guest 1280 map. 2x is that map at twice the guest size whatever the scene
    // scale is. Full matches the render resolution. RL_ANISO2 is already the text "2x".
    constexpr const char* kShadowMap[] = { "RL_SHNAT", "RL_ANISO2", "RL_SHFULL" };

    constexpr GameMenuSettings::ValueList kValueLists[] =
    {
        { "MENU_DISPLAY_EXTRA_0", kDisplayModes, 2 },
        { "MENU_DISPLAY_EXTRA_1", nullptr, 0 }, // filled in by BuildMenuData
        { "MENU_DISPLAY_EXTRA_2", kAspects, 2 },
        { "MENU_DISPLAY_EXTRA_3", kFrameLimits, 2 },
        { "MENU_DISPLAY_EXTRA_4", kFilters, 5 },
        { "MENU_DISPLAY_EXTRA_5", kDrawDistances, 2 },
        { "MENU_DISPLAY_EXTRA_6", kStreamingMemory, 3 },
        { "MENU_DISPLAY_EXTRA_7", kAntiAliasing, 4 },
        { "MENU_DISPLAY_EXTRA_8", kShadowMap, 3 },
    };

    constexpr GameMenuSettings::Text kTexts[] =
    {
        { "RL_GFX", "PC settings" }, { "RL_DISPMODE", "Display mode" }, { "RL_RENDRES", "Render resolution" }, { "RL_ASPECT", "Aspect ratio" },
        { "RL_VSYNC", "VSync" }, { "RL_FPSLIM", "Frame limit" }, { "RL_TEXFILT", "Anisotropic filtering" },
        { "RL_FULLSCR", "Fullscreen" }, { "RL_WINDOWED", "Windowed" },
        { "RL_R720", "1280x720" }, { "RL_R1080", "1920x1080" }, { "RL_R1440", "2560x1440" }, { "RL_R2160", "3840x2160" },
        { "RL_KEEP169", "Keep 16:9" }, { "RL_STRETCH", "Stretch" },
        { "RL_FPS30", "30" }, { "RL_FPS60", "60" },
        { "RL_ANISO2", "2x" }, { "RL_ANISO4", "4x" }, { "RL_ANISO8", "8x" }, { "RL_ANISO16", "16x" },
        { "RL_DRAWDIST", "Draw distance (needs restart)" },
        { "RL_DD1", "1x" }, { "RL_DD2", "2x" },
        { "RL_MSENS", "Mouse sensitivity" }, { "RL_MINV", "Invert mouse" },
        { "RL_GYRO", "Gyro aim" }, { "RL_GSENS", "Gyro sensitivity" },
        { "RL_STREAM", "Streaming memory (needs restart)" }, { "RL_SMCON", "Console" }, { "RL_SM40", "+40 MB" }, { "RL_SM52", "+52 MB" },
        { "RL_ANTIALIAS", "Anti-aliasing" }, { "RL_AA1", "Edges" }, { "RL_AA2", "TAA" }, { "RL_AA3", "TAA+edges" },
        { "RL_SHADOW", "Shadow map" }, { "RL_SHNAT", "Native" }, { "RL_SHFULL", "Full" },
    };

    constexpr int32_t kFps[] = { 30, 60 };
    constexpr uint32_t kAnisotropy[] = { 0, 2, 4, 8, 16 }; // 0: the filtering the game asks for
    constexpr int32_t kDrawDistance[] = { 1, 2 };

    template<typename T, size_t N>
    int32_t Nearest(const T (&values)[N], double value)
    {
        int32_t best = 0;
        for (int32_t i = 1; i < int32_t(N); i++)
            if (std::fabs(double(values[i]) - value) < std::fabs(double(values[best]) - value))
                best = i;
        return best;
    }

    // The menu data with the render resolutions this screen offers. Built once, when the game
    // first reads its files (the window exists then) or on the first input poll; either way before
    // the player can change a row. File loading and input polling run on different threads, so the
    // build goes through a function-local static (its initialization is thread-safe).
    int32_t s_resolutions[std::size(kResolutions)];
    uint32_t s_resolutionCount = 0;
    const char* s_resolutionKeys[std::size(kResolutions)];
    GameMenuSettings::Row s_rows[std::size(kRows)];
    GameMenuSettings::ValueList s_valueLists[std::size(kValueLists)];

    bool BuildMenuDataImpl()
    {
        int screenWidth = 0, screenHeight = 0;
        const bool haveScreen = GameWindow::GetDesktopSize(&screenWidth, &screenHeight);

        for (uint32_t i = 0; i < std::size(kResolutions); i++)
        {
            const Resolution& resolution = kResolutions[i];
            const bool fits = !haveScreen || (resolution.width <= screenWidth && resolution.height <= screenHeight);
            // 720p is always offered, even if the screen reports a smaller or broken size.
            const bool fallback = resolution.scale == 1.0f;
            // Keep the resolution from the configuration even when the screen is smaller now (a
            // larger one may have been used when it was set), so the menu shows the setting the
            // game was started with.
            const bool configured = std::fabs(resolution.scale - Config::ResolutionScale) < 0.001f;
            if (!fits && !fallback && !configured)
                continue;
            s_resolutionKeys[s_resolutionCount] = resolution.key;
            s_resolutions[s_resolutionCount++] = int32_t(i);
        }

        for (uint32_t i = 0; i < std::size(kRows); i++)
            s_rows[i] = kRows[i];
        s_rows[kResolutionRow].count = s_resolutionCount;

        if constexpr (Debug::kEnabled)
        {
            std::string resolutions;
            for (uint32_t i = 0; i < s_resolutionCount; i++)
            {
                const Resolution& resolution = kResolutions[s_resolutions[i]];
                resolutions += fmt::format("{}{}x{}", i == 0 ? "" : ", ", resolution.width, resolution.height);
            }
            LOGF_UTILITY("Pause menu: render resolutions for a {}x{} screen: {}", screenWidth, screenHeight, resolutions);
        }

        for (uint32_t i = 0; i < std::size(kValueLists); i++)
            s_valueLists[i] = kValueLists[i];
        s_valueLists[kResolutionList].keys = s_resolutionKeys;
        s_valueLists[kResolutionList].count = s_resolutionCount;

        return true;
    }

    void BuildMenuData()
    {
        static const bool s_built = BuildMenuDataImpl();
        (void)s_built;
    }

    int32_t ResolutionIndex(float scale)
    {
        BuildMenuData();
        for (uint32_t i = 0; i < s_resolutionCount; i++)
            if (std::fabs(kResolutions[s_resolutions[i]].scale - scale) < 0.001f)
                return int32_t(i);
        return 0;
    }

    // The value index each row shows for the current host configuration.
    int32_t FromConfig(uint32_t row)
    {
        switch (row)
        {
        case 0: return Config::Fullscreen ? 0 : 1;
        case 1: return ResolutionIndex(Config::ResolutionScale);
        case 2: return Config::AspectRatio == EAspectRatio::Stretch ? 1 : 0;
        case 3: return Config::VSync ? 1 : 0;
        case 4: return Nearest(kFps, Config::FPS);
        case 5: return Nearest(kAnisotropy, Config::AnisotropicFiltering);
        case 6: return Nearest(kDrawDistance, Config::DrawDistance);
        case 7: return int32_t(std::lround(std::clamp(float(Config::MouseSensitivity), 0.0f, 10.0f)));
        case 8: return Config::InvertMouse ? 1 : 0;
        case 9: return Config::GyroAim ? 1 : 0;
        case 10: return int32_t(std::lround(std::clamp(float(Config::GyroSensitivity), 0.0f, 10.0f)));
        case 11: return std::clamp<int32_t>(Config::StreamingMemory, 0, 2);
        case 12: return (Config::TemporalAA ? 2 : 0) + (Config::EdgeAntiAliasing ? 1 : 0);
        case 13: return std::clamp<int32_t>(Config::ShadowMapResolution, 0, 2);
        }
        return 0;
    }

    // Jumping to the screen doesn't redraw the menu list (it keeps showing the Game rows until a
    // value changes), so entering it taps right then left on the first row: the game redraws on
    // the change and the second tap restores the value. The menu acts when the button is
    // released, so each tap is a short press, then a wait until the value has changed (right) or
    // is back (left); changes are ignored until then, and after a timeout the value is put back.
    enum class Refresh { Idle, Right, WaitRight, Left, WaitLeft };
    Refresh g_refresh = Refresh::Idle;      // input thread only (Poll and InjectedButtons)
    int32_t g_refreshOriginal = 0;
    int64_t g_refreshStartNs = 0, g_refreshPhaseNs = 0;
    constexpr int64_t kPressNs = 80'000'000, kTimeoutNs = 3'000'000'000;

    int64_t NowNs() { return std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch()).count(); }

    std::atomic<bool> g_windowPending{ false };
    std::atomic<bool> g_savePending{ false };

    void ToConfig(uint32_t row, int32_t value)
    {
        switch (row)
        {
        case 0:
            Config::Fullscreen = value == 0;
            g_windowPending = true;
            break;
        case 1:
        {
            value = std::clamp<int32_t>(value, 0, int32_t(s_resolutionCount) - 1);
            const float scale = kResolutions[s_resolutions[value]].scale;
            Config::ResolutionScale = scale;
            // Also resizes a windowed window to the new render resolution (GameWindow).
            Video::RequestResolutionScale(scale);
            break;
        }
        case 2:
            Config::AspectRatio = value == 1 ? EAspectRatio::Stretch : EAspectRatio::Fit;
            g_needsResize = true;
            break;
        case 3:
            Config::VSync = value == 1;
            break;
        case 4:
            Config::FPS = kFps[value];
            break;
        case 5:
            Config::AnisotropicFiltering = kAnisotropy[value];
            break;
        case 6:
            // Read back at the next start (gta4_draw_distance.cpp). The running distances stay as loaded.
            Config::DrawDistance = kDrawDistance[value];
            LOGF_UTILITY("Pause menu: draw distance x{} takes effect on the next start", kDrawDistance[value]);
            break;
        case 7:
            Config::MouseSensitivity = float(value);
            break;
        case 8:
            Config::InvertMouse = value == 1;
            break;
        case 9:
            Config::GyroAim = value == 1;
            break;
        case 10:
            Config::GyroSensitivity = float(value);
            break;
        case 11:
            // Read at the next start (gta4_streaming_heap.cpp): the heap is created once.
            Config::StreamingMemory = value;
            LOGF_UTILITY("Pause menu: streaming memory {} takes effect on the next start", value);
            break;
        case 12:
            // Applied at the next swap (XenosBridge reads the config like edge_aa and shadow_filter).
            Config::EdgeAntiAliasing = (value & 1) != 0;
            Config::TemporalAA = (value & 2) != 0;
            LOGF_UTILITY("Pause menu: anti-aliasing -> {}{}", Config::TemporalAA ? "TAA" : "no TAA",
                Config::EdgeAntiAliasing ? " + game edges" : "");
            break;
        case 13:
            Config::ShadowMapResolution = std::clamp<int32_t>(value, 0, 2);
            LOGF_UTILITY("Pause menu: shadow map -> {}", value == 0 ? "native" : value == 1 ? "2x" : "full");
            break;
        }
        g_savePending = true;
    }

    int32_t* Pref(uint32_t id)
    {
        return static_cast<int32_t*>(g_memory.Translate(GameMenuSettings::kPrefsAddress + id * 4));
    }
}

const GameMenuSettings::Row* GameMenuSettings::Rows(uint32_t* count)
{
    BuildMenuData();
    *count = uint32_t(std::size(s_rows));
    return s_rows;
}

const GameMenuSettings::ValueList* GameMenuSettings::ValueLists(uint32_t* count)
{
    BuildMenuData();
    *count = uint32_t(std::size(s_valueLists));
    return s_valueLists;
}

const GameMenuSettings::Text* GameMenuSettings::Texts(uint32_t* count)
{
    *count = uint32_t(std::size(kTexts));
    return kTexts;
}

void GameMenuSettings::Poll(int32_t currentScreen, int32_t settingsScreen)
{
    BuildMenuData();
    static int32_t s_shown[std::size(kRows)];
    static bool s_initialised = false;
    static int32_t s_previousScreen = -1;
    const bool onDisplay = currentScreen == settingsScreen;
    const int64_t now = NowNs();
    const int32_t first = int32_t(ByteSwap(uint32_t(*Pref(s_rows[0].prefId))));
    if (onDisplay && s_previousScreen != settingsScreen && s_initialised)
    {
        g_refresh = Refresh::Right;
        g_refreshOriginal = first;
        g_refreshStartNs = g_refreshPhaseNs = now;
    }
    s_previousScreen = currentScreen;
    bool refreshEnded = false;
    if (g_refresh != Refresh::Idle)
    {
        switch (g_refresh)
        {
        case Refresh::Right:
            if (now - g_refreshPhaseNs >= kPressNs) { g_refresh = Refresh::WaitRight; g_refreshPhaseNs = now; }
            break;
        case Refresh::WaitRight:
            if (first != g_refreshOriginal) { g_refresh = Refresh::Left; g_refreshPhaseNs = now; }
            break;
        case Refresh::Left:
            if (now - g_refreshPhaseNs >= kPressNs) { g_refresh = Refresh::WaitLeft; g_refreshPhaseNs = now; }
            break;
        case Refresh::WaitLeft:
            if (first == g_refreshOriginal) { g_refresh = Refresh::Idle; refreshEnded = true; }
            break;
        default:
            break;
        }
        if (g_refresh != Refresh::Idle && (now - g_refreshStartNs > kTimeoutNs || !onDisplay))
        {
            g_refresh = Refresh::Idle;
            refreshEnded = true;
        }
    }
    if constexpr (Debug::kEnabled)
    {
        static Refresh s_logged = Refresh::Idle;
        static int32_t s_loggedFirst = -1;
        if (g_refresh != s_logged || first != s_loggedFirst)
            LOGF_UTILITY("Pause menu refresh: phase {} first row {} (original {}) after {} ms", int(g_refresh), first, g_refreshOriginal, (now - g_refreshStartNs) / 1000000);
        s_logged = g_refresh;
        s_loggedFirst = first;
    }
    const bool refreshing = g_refresh != Refresh::Idle;

    for (uint32_t i = 0; i < std::size(kRows); i++)
    {
        int32_t* slot = Pref(s_rows[i].prefId);
        const int32_t guest = int32_t(ByteSwap(uint32_t(*slot)));
        if (!onDisplay || !s_initialised)
        {
            if constexpr (Debug::kEnabled)
            {
                // (Loading the profile resets every slot once.)
                static uint32_t s_changes[std::size(kRows)]{};
                if (s_initialised && guest != s_shown[i] && ++s_changes[i] == 2)
                {
                    LOGF_WARNING("Pause menu: the game changed setting slot {} ({}) from {} to {}; it is not free",
                        s_rows[i].prefId, s_rows[i].pref, s_shown[i], guest);
                }
            }
            // Show the host value (also undoes the game resetting or loading the slot).
            const int32_t value = FromConfig(i);
            if (guest != value)
                *slot = int32_t(ByteSwap(uint32_t(value)));
            s_shown[i] = value;
            continue;
        }
        if (refreshing)
        {
            s_shown[i] = guest; // the refresh taps, not the player
            continue;
        }
        if (refreshEnded)
        {
            // Put the setting back if the refresh ended off its starting value (timeout).
            if (guest != FromConfig(i))
                *slot = int32_t(ByteSwap(uint32_t(FromConfig(i))));
            s_shown[i] = FromConfig(i);
            continue;
        }
        if (guest != s_shown[i])
        {
            const int32_t value = std::clamp<int32_t>(guest, 0, int32_t(s_rows[i].count) - 1);
            s_shown[i] = value;
            LOGF_UTILITY("Pause menu: {} -> value {}", s_rows[i].labelText, value);
            ToConfig(i, value);
        }
    }
    s_initialised = true;
}

void GameMenuSettings::ApplyOnMainThread()
{
    if (g_windowPending.exchange(false))
        GameWindow::SetFullscreen(Config::Fullscreen);
    if (g_savePending.exchange(false))
        Config::Save();
}

uint16_t GameMenuSettings::InjectedButtons()
{
    constexpr uint16_t kDpadLeft = 0x0004, kDpadRight = 0x0008;
    switch (g_refresh)
    {
    case Refresh::Right: return kDpadRight;
    case Refresh::Left: return kDpadLeft;
    default: return 0;
    }
}
