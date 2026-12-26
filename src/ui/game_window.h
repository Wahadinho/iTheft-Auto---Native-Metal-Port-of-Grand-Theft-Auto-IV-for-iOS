#include <atomic>
#pragma once

#include <plume_render_interface_types.h>
#include <user/config.h>
#include <sdl_events.h>

// Default to native display resolution (detected at runtime)
// These are fallback values if detection fails
#define DEFAULT_WIDTH 1920
#define DEFAULT_HEIGHT 1080
#define MIN_WIDTH 640
#define MIN_HEIGHT 480

class GameWindow
{
public:
    static inline SDL_Window* s_pWindow = nullptr;
    static inline plume::RenderWindow s_renderWindow;

    static inline int s_x;
    static inline int s_y;
    static inline int s_width = DEFAULT_WIDTH;
    static inline int s_height = DEFAULT_HEIGHT;
    // The window display's desktop size, queried on the main thread (the menu reads it from the
    // input thread).
    static inline int s_desktopWidth = 0;
    static inline int s_desktopHeight = 0;

    static inline bool s_isFocused;
    static inline std::atomic<bool> s_inBackground{ false };
    static inline bool s_isFullscreenCursorVisible;
    static inline bool s_isChangingDisplay;

    static const char* GetTitle();
    static void SetTitle(const char* title = nullptr);
    static void SetTitleBarColour();
    static void UpdateRefreshRate();
    static bool IsFullscreen();
    static bool SetFullscreen(bool isEnabled);
    static void SetFullscreenCursorVisibility(bool isVisible);
    static void ApplyCursorVisibility(bool isVisible);
    static bool IsMaximised();
    static EWindowState SetMaximised(bool isEnabled);
    static SDL_Rect GetDimensions();
    static void GetSizeInPixels(int *w, int *h);
    // Size of the internal render in pixels (the game's 1280x720 EDRAM times the resolution
    // scale). In windowed mode the window's drawable is exactly this; it only changes with the
    // resolution setting.
    static void GetRenderSize(int *w, int *h);
    // Size of the desktop (current mode) the window is on in pixels (not DPI-scaled screen
    // coordinates); false if it cannot be determined.
    static bool GetDesktopSize(int *w, int *h);
    static void UpdateDesktopSize();
    // Queue a windowed-mode resize to the current render resolution (applied in Update, main
    // thread). center false keeps the window's position (DPI scale changes).
    static void RequestRenderSize(bool center = true);
    static void SetRenderSize(bool center = true);
    static void SetDimensions(int w, int h, int x = SDL_WINDOWPOS_CENTERED, int y = SDL_WINDOWPOS_CENTERED);
    static void ResetDimensions();
    static SDL_WindowFlags GetWindowFlags();
    static int GetDisplayCount();
    static int GetDisplay();
    static void SetDisplay(int displayIndex);
    static std::vector<SDL_DisplayMode> GetDisplayModes(bool ignoreInvalidModes = true, bool ignoreRefreshRates = true);
    static int FindNearestDisplayMode();
    static bool IsPositionValid();
    static void Init(const char* sdlVideoDriver = nullptr);
    static void Update();
};
