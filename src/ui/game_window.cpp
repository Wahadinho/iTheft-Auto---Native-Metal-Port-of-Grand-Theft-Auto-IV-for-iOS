#if defined(__APPLE__)
#include <TargetConditionals.h>
#endif
#ifdef __APPLE__
#include <SDL3/SDL_metal.h>
#endif
#include "game_window.h"
#include "imgui_menu.h"
#include "cheats_menu.h"
#include "settings_menu.h"
#include <gpu/video.h>
#include <gpu/display_sync.h>
#include <os/logger.h>
#include <os/user.h>
#include <os/version.h>
#include <app.h>
#include <sdl_listener.h>
#include <debugging/debug_options.h>
#include <algorithm>
#include <atomic>
#include <cmath>

extern std::atomic<bool> g_captureRequested; // kernel/xam.cpp

#if _WIN32
#include <dwmapi.h>
#include <shellscalingapi.h>
#endif


bool m_isFullscreenKeyReleased = true;
bool m_isResizing = false;

// 0: none, 1: resize and centre, 2: resize keeping the position (DPI scale changes).
static std::atomic<int> s_renderSizeRequest{ 0 };

// Window sizes in SDL are in screen coordinates; the render size is in pixels. On a scaled
// (HiDPI) display a window of N screen coordinates has N * density pixels.
static float WindowPixelDensity()
{
    if (GameWindow::s_pWindow == nullptr)
        return 1.0f;

    int width = 0, height = 0, pixelWidth = 0, pixelHeight = 0;
    if (!SDL_GetWindowSize(GameWindow::s_pWindow, &width, &height) || width <= 0 || height <= 0)
        return 1.0f;
    if (!SDL_GetWindowSizeInPixels(GameWindow::s_pWindow, &pixelWidth, &pixelHeight) || pixelWidth <= 0 || pixelHeight <= 0)
        return 1.0f;

    return float(pixelWidth) / float(width);
}

static float DisplayPixelDensity(SDL_DisplayID display)
{
    const SDL_DisplayMode* mode = SDL_GetDesktopDisplayMode(display);
    return mode != nullptr && mode->pixel_density > 0.0f ? mode->pixel_density : 1.0f;
}

// Window size (screen coordinates) that has the render size (pixels) as its drawable.
static void GetRenderWindowSize(int* width, int* height)
{
    int renderWidth = 0, renderHeight = 0;
    GameWindow::GetRenderSize(&renderWidth, &renderHeight);

    const float density = WindowPixelDensity();
    *width = std::max(1, int(std::lround(double(renderWidth) / double(density))));
    *height = std::max(1, int(std::lround(double(renderHeight) / double(density))));
}

bool Window_OnSDLEvent(void*, SDL_Event* event)
{
    // A key being assigned in the settings menu goes there only.
    if (SettingsMenu::OnSDLEvent(event))
        return true;

    if (ImGui::GetIO().BackendPlatformUserData != nullptr)
        ImGui_ImplSDL3_ProcessEvent(event);

    for (auto listener : GetEventListeners())
    {
        if (listener->OnSDLEvent(event))
        {
            return true;
        }
    }

    switch (event->type)
    {
        case SDL_EVENT_QUIT:
        {
            App::RequestExit();

            break;
        }

        case SDL_EVENT_KEY_DOWN:
        {
            if (CheatsMenu::OnKeyDown(event->key.key, event->key.repeat))
                break;

            // Dev builds with [Debug] TRACE_KEYBINDINGS = true: the capture key (default "=",
            // [Debug] CAPTURE_KEY = "<SDL key name>").
            if constexpr (Debug::kEnabled)
            {
                static const SDL_Keycode s_captureKey = []
                {
                    if (Debug::Get("TRACE_KEYBINDINGS") == nullptr)
                        return SDLK_UNKNOWN;
                    const char* name = Debug::Get("CAPTURE_KEY");
                    const SDL_Keycode key = name != nullptr ? SDL_GetKeyFromName(name) : SDLK_UNKNOWN;
                    return key != SDLK_UNKNOWN ? key : SDLK_EQUALS;
                }();
                if (s_captureKey != SDLK_UNKNOWN && event->key.key == s_captureKey && !event->key.repeat)
                    g_captureRequested = true;
            }

            switch (event->key.key)
            {
                // Toggle fullscreen on ALT+ENTER.
                case SDLK_RETURN:
                {
                    if (!(event->key.mod & SDL_KMOD_ALT) || !m_isFullscreenKeyReleased)
                        break;

                    Config::Fullscreen = GameWindow::SetFullscreen(!GameWindow::IsFullscreen());

                    if (Config::Fullscreen)
                    {
                        Config::Monitor = GameWindow::GetDisplay();
                    }
                    else
                    {
                        // Windowed mode stays at the render resolution size: undo a maximised
                        // state instead of restoring it.
                        GameWindow::SetMaximised(false);
                        Config::WindowState = EWindowState::Normal;
                    }

                    // Block holding ALT+ENTER spamming window changes.
                    m_isFullscreenKeyReleased = false;

                    break;
                }

                // Restore the render resolution's window size and centre the window on F2.
                case SDLK_F2:
                    Config::Fullscreen = GameWindow::SetFullscreen(false);
                    GameWindow::ResetDimensions();
                    GameWindow::SetDimensions(GameWindow::s_width, GameWindow::s_height);
                    break;

                // Recentre window on F3.
                case SDLK_F3:
                {
                    if (GameWindow::IsFullscreen())
                        break;

                    GameWindow::SetDimensions(GameWindow::s_width, GameWindow::s_height);

                    break;
                }
            }

            break;
        }

        case SDL_EVENT_KEY_UP:
        {
            switch (event->key.key)
            {
                // Allow user to input ALT+ENTER again.
                case SDLK_RETURN:
                    m_isFullscreenKeyReleased = true;
                    break;
            }
            break;
        }

        case SDL_EVENT_WINDOW_FOCUS_LOST:
            GameWindow::s_isFocused = false;
            SDL_ShowCursor();
            break;

        case SDL_EVENT_WILL_ENTER_BACKGROUND:
        case SDL_EVENT_DID_ENTER_BACKGROUND:
            GameWindow::s_inBackground.store(true, std::memory_order_release);
            GameWindow::s_isFocused = false;
            break;

        case SDL_EVENT_WILL_ENTER_FOREGROUND:
        case SDL_EVENT_DID_ENTER_FOREGROUND:
            GameWindow::s_inBackground.store(false, std::memory_order_release);
            GameWindow::s_isFocused = true;
            break;

        case SDL_EVENT_WINDOW_FOCUS_GAINED:
            GameWindow::s_inBackground.store(false, std::memory_order_release);
        {
            GameWindow::s_isFocused = true;

            if (GameWindow::IsFullscreen())
                GameWindow::ApplyCursorVisibility(GameWindow::s_isFullscreenCursorVisible);

            break;
        }

        case SDL_EVENT_WINDOW_RESTORED:
            Config::WindowState = EWindowState::Normal;
            break;

        case SDL_EVENT_WINDOW_MAXIMIZED:
            // Windowed mode has a fixed size (the render resolution); undo a maximise request.
            GameWindow::SetMaximised(false);
            Config::WindowState = EWindowState::Normal;
            break;

        case SDL_EVENT_WINDOW_RESIZED:
            m_isResizing = true;
            Config::WindowSize = -1;
            GameWindow::s_width = event->window.data1;
            GameWindow::s_height = event->window.data2;
            GameWindow::SetTitle(fmt::format("{} - [{}x{}]", GameWindow::GetTitle(), GameWindow::s_width, GameWindow::s_height).c_str());
            break;

        case SDL_EVENT_WINDOW_MOVED:
            GameWindow::s_x = event->window.data1;
            GameWindow::s_y = event->window.data2;
            break;

        case SDL_EVENT_WINDOW_DISPLAY_SCALE_CHANGED:
            // The DPI scale can be applied after mapping (Wayland, macOS) or when the window moves
            // to another display: keep the drawable at the render resolution, without moving the
            // window.
            if (!GameWindow::IsFullscreen())
                GameWindow::RequestRenderSize(false);
            GameWindow::UpdateDesktopSize();
            break;

        case SDL_EVENT_WINDOW_DISPLAY_CHANGED:
        case SDL_EVENT_DISPLAY_CURRENT_MODE_CHANGED:
            GameWindow::UpdateRefreshRate();
            GameWindow::UpdateDesktopSize();
            break;
    }

    return true;
}

void GameWindow::Init(const char* sdlVideoDriver)
{
#ifdef __linux__
    SDL_SetHint("SDL_APP_ID", "reliberty");
#endif

    if (sdlVideoDriver)
        SDL_SetHint(SDL_HINT_VIDEO_DRIVER, sdlVideoDriver);

    if (!SDL_InitSubSystem(SDL_INIT_VIDEO) && sdlVideoDriver)
    {
        LOGFN_ERROR("Failed to initialise the SDL video driver: \"{}\". Falling back to default.", sdlVideoDriver);
        SDL_ResetHint(SDL_HINT_VIDEO_DRIVER);
        SDL_InitSubSystem(SDL_INIT_VIDEO);
    }

    auto videoDriverName = SDL_GetCurrentVideoDriver();

    if (videoDriverName)
        LOGFN("SDL video driver: \"{}\"", videoDriverName);

    SDL_AddEventWatch(Window_OnSDLEvent, s_pWindow);

#ifdef _WIN32
    SetProcessDpiAwareness(PROCESS_PER_MONITOR_DPI_AWARE);
#endif

    s_x = Config::WindowX;
    s_y = Config::WindowY;

    // Windowed mode is not resizable: the window is the render resolution. Fullscreen keeps the
    // desktop size and scales the render to it. The render size is in pixels, SDL's window sizes
    // are in screen coordinates, so divide by the (HiDPI) display's pixel density.
    int renderWidth = 0, renderHeight = 0;
    GetRenderSize(&renderWidth, &renderHeight);

    SDL_DisplayID display = SDL_GetPrimaryDisplay();
    if (s_x != -1 && s_y != -1 && !SDL_WINDOWPOS_ISCENTERED(s_x) && !SDL_WINDOWPOS_ISCENTERED(s_y))
    {
        const SDL_Point point{ s_x, s_y };
        if (const SDL_DisplayID atPoint = SDL_GetDisplayForPoint(&point))
            display = atPoint;
    }

    const float density = DisplayPixelDensity(display);
    s_width = std::max(1, int(std::lround(double(renderWidth) / double(density))));
    s_height = std::max(1, int(std::lround(double(renderHeight) / double(density))));
    Config::WindowWidth = s_width;
    Config::WindowHeight = s_height;

    if (s_x == -1 && s_y == -1)
        s_x = s_y = SDL_WINDOWPOS_CENTERED;

    if (!IsPositionValid())
    {
        s_x = s_y = SDL_WINDOWPOS_CENTERED;
        Config::WindowX = s_x;
        Config::WindowY = s_y;
    }

    SDL_PropertiesID windowProps = SDL_CreateProperties();
    SDL_SetStringProperty(windowProps, SDL_PROP_WINDOW_CREATE_TITLE_STRING, GetTitle());
    SDL_SetNumberProperty(windowProps, SDL_PROP_WINDOW_CREATE_X_NUMBER, s_x);
    SDL_SetNumberProperty(windowProps, SDL_PROP_WINDOW_CREATE_Y_NUMBER, s_y);
    SDL_SetNumberProperty(windowProps, SDL_PROP_WINDOW_CREATE_WIDTH_NUMBER, s_width);
    SDL_SetNumberProperty(windowProps, SDL_PROP_WINDOW_CREATE_HEIGHT_NUMBER, s_height);
    SDL_SetNumberProperty(windowProps, SDL_PROP_WINDOW_CREATE_FLAGS_NUMBER, GetWindowFlags());
    s_pWindow = SDL_CreateWindowWithProperties(windowProps);
    SDL_DestroyProperties(windowProps);

    if (s_pWindow == nullptr)
        LOGFN_ERROR("Failed to create the window: {}", SDL_GetError());

    if (IsFullscreen())
        SDL_HideCursor();

    SetDisplay(Config::Monitor);
    SetTitle();

    const SDL_PropertiesID windowProperties = SDL_GetWindowProperties(s_pWindow);

#if defined(_WIN32)
    s_renderWindow = (HWND)SDL_GetPointerProperty(windowProperties, SDL_PROP_WINDOW_WIN32_HWND_POINTER, nullptr);

    if (Config::DisableDWMRoundedCorners)
    {
        DWM_WINDOW_CORNER_PREFERENCE wcp = DWMWCP_DONOTROUND;
        DwmSetWindowAttribute(s_renderWindow, DWMWA_WINDOW_CORNER_PREFERENCE, &wcp, sizeof(wcp));
    }
#elif defined(__APPLE__)
    {
        SDL_MetalView metalView = SDL_Metal_CreateView(s_pWindow);
        void* metalLayer = SDL_Metal_GetLayer(metalView);
        void* nativeWin = SDL_GetPointerProperty(windowProperties, SDL_PROP_WINDOW_UIKIT_WINDOW_POINTER, nullptr);
        if (!nativeWin)
            nativeWin = SDL_GetPointerProperty(windowProperties, SDL_PROP_WINDOW_COCOA_WINDOW_POINTER, nullptr);
        s_renderWindow = { nativeWin, metalLayer };
    }
#elif defined(SDL_VULKAN_ENABLED)
    s_renderWindow = s_pWindow;
#elif defined(__linux__)
    s_renderWindow = {
        (Display*)SDL_GetPointerProperty(windowProperties, SDL_PROP_WINDOW_X11_DISPLAY_POINTER, nullptr),
        (Window)SDL_GetNumberProperty(windowProperties, SDL_PROP_WINDOW_X11_WINDOW_NUMBER, 0) };
#else
    static_assert(false, "Unknown platform.");
#endif

    SetTitleBarColour();

    SDL_ShowWindow(s_pWindow);

    // The display's DPI scale (and the display a window opens on) can be known only after the
    // window is mapped; make the drawable exactly the render resolution.
    SDL_SyncWindow(s_pWindow);
    SetRenderSize(false);

    int pixelWidth = 0, pixelHeight = 0;
    SDL_GetWindowSizeInPixels(s_pWindow, &pixelWidth, &pixelHeight);
#if defined(__APPLE__) && TARGET_OS_IPHONE
    if (pixelWidth > 0 && pixelHeight > 0) {
        s_width = pixelWidth;
        s_height = pixelHeight;
        Config::WindowWidth = s_width;
        Config::WindowHeight = s_height;
    }
#endif
    LOGF_UTILITY("Window: {}x{} screen coordinates, {}x{} pixels ({})", s_width, s_height, pixelWidth, pixelHeight,
        IsFullscreen() ? "fullscreen" : "windowed");

    UpdateRefreshRate();
    UpdateDesktopSize();
}

void GameWindow::UpdateRefreshRate()
{
    // The exact rate (119.88 Hz is 119880/1000), for the vblank (gpu/display_sync.h).
    const SDL_DisplayMode* mode = SDL_GetCurrentDisplayMode(SDL_GetDisplayForWindow(s_pWindow));
    if (mode == nullptr)
        DisplaySync::SetRefreshRate(0.0, "unknown");
    else if (mode->refresh_rate_numerator > 0 && mode->refresh_rate_denominator > 0)
        DisplaySync::SetRefreshRate(double(mode->refresh_rate_numerator) / mode->refresh_rate_denominator, "display mode");
    else
        DisplaySync::SetRefreshRate(mode->refresh_rate, "display mode");
}

void GameWindow::Update()
{
    // Resolution changes go through RequestRenderSize (the menu and the live switch run on other
    // threads); windowed mode's window follows them.
    if (const int request = s_renderSizeRequest.exchange(0); request != 0)
        SetRenderSize(request == 1);

    if (!GameWindow::IsFullscreen() && !GameWindow::IsMaximised() && !s_isChangingDisplay)
    {
        Config::WindowX = GameWindow::s_x;
        Config::WindowY = GameWindow::s_y;
        Config::WindowWidth = GameWindow::s_width;
        Config::WindowHeight = GameWindow::s_height;
    }

    if (m_isResizing)
    {
        SetTitle();
        m_isResizing = false;
    }

    if (g_needsResize)
        s_isChangingDisplay = false;
}

const char* GameWindow::GetTitle()
{
    return "reliberty";
}

void GameWindow::SetTitle(const char* title)
{
    SDL_SetWindowTitle(s_pWindow, title ? title : GetTitle());
}

void GameWindow::SetTitleBarColour()
{
#if _WIN32
    if (os::user::IsDarkTheme())
    {
        auto version = os::version::GetOSVersion();

        if (version.Major < 10 || version.Build <= 17763)
            return;

        auto flag = version.Build >= 18985
            ? DWMWA_USE_IMMERSIVE_DARK_MODE
            : 19; // DWMWA_USE_IMMERSIVE_DARK_MODE_BEFORE_20H1

        const DWORD useImmersiveDarkMode = 1;
        DwmSetWindowAttribute(s_renderWindow, flag, &useImmersiveDarkMode, sizeof(useImmersiveDarkMode));
    }
#endif
}

bool GameWindow::IsFullscreen()
{
    return (SDL_GetWindowFlags(s_pWindow) & SDL_WINDOW_FULLSCREEN) != 0;
}

bool GameWindow::SetFullscreen(bool isEnabled)
{
    if (isEnabled)
    {
        SDL_SetWindowFullscreen(s_pWindow, true);
        ApplyCursorVisibility(s_isFullscreenCursorVisible);
    }
    else
    {
        SDL_SetWindowFullscreen(s_pWindow, false);
        SDL_ShowCursor();

        int width = 0, height = 0;
        GetRenderWindowSize(&width, &height);
        SetDimensions(width, height, Config::WindowX, Config::WindowY);
    }

    return isEnabled;
}
    
void GameWindow::SetFullscreenCursorVisibility(bool isVisible)
{
    s_isFullscreenCursorVisible = isVisible;

    ApplyCursorVisibility(IsFullscreen() ? s_isFullscreenCursorVisible : true);
}

void GameWindow::ApplyCursorVisibility(bool isVisible)
{
    if (isVisible)
        SDL_ShowCursor();
    else
        SDL_HideCursor();
}

bool GameWindow::IsMaximised()
{
    return (SDL_GetWindowFlags(s_pWindow) & SDL_WINDOW_MAXIMIZED) != 0;
}

EWindowState GameWindow::SetMaximised(bool isEnabled)
{
    if (isEnabled)
    {
        SDL_MaximizeWindow(s_pWindow);
    }
    else
    {
        SDL_RestoreWindow(s_pWindow);
    }

    return isEnabled
        ? EWindowState::Maximised
        : EWindowState::Normal;
}

SDL_Rect GameWindow::GetDimensions()
{
    SDL_Rect rect{};

    SDL_GetWindowPosition(s_pWindow, &rect.x, &rect.y);
    SDL_GetWindowSize(s_pWindow, &rect.w, &rect.h);

    return rect;
}

void GameWindow::GetSizeInPixels(int *w, int *h)
{
    SDL_GetWindowSizeInPixels(s_pWindow, w, h);
}

void GameWindow::GetRenderSize(int *w, int *h)
{
    // The game renders at 1280x720; the resolution setting scales the host images (XenosBridge).
    *w = int(std::lround(1280.0f * float(Config::ResolutionScale)));
    *h = int(std::lround(720.0f * float(Config::ResolutionScale)));
}

bool GameWindow::GetDesktopSize(int *w, int *h)
{
    if (s_desktopWidth <= 0 || s_desktopHeight <= 0)
        return false;

    *w = s_desktopWidth;
    *h = s_desktopHeight;
    return true;
}

void GameWindow::UpdateDesktopSize()
{
    const SDL_DisplayID display = s_pWindow != nullptr ? SDL_GetDisplayForWindow(s_pWindow) : SDL_GetPrimaryDisplay();
    const SDL_DisplayMode* mode = SDL_GetDesktopDisplayMode(display);

    if (mode == nullptr)
    {
        s_desktopWidth = s_desktopHeight = 0;
        return;
    }

    // Compare the render resolutions (pixels) with the screen in pixels, not screen coordinates.
    const float density = mode->pixel_density > 0.0f ? mode->pixel_density : 1.0f;
    s_desktopWidth = int(std::lround(double(mode->w) * double(density)));
    s_desktopHeight = int(std::lround(double(mode->h) * double(density)));
    LOGF_UTILITY("Display {}: {}x{} screen coordinates at pixel density {} ({}x{} pixels)",
        display, mode->w, mode->h, density, s_desktopWidth, s_desktopHeight);
}

void GameWindow::RequestRenderSize(bool center)
{
    s_renderSizeRequest = center ? 1 : 2;
}

void GameWindow::SetRenderSize(bool center)
{
    if (IsFullscreen())
        return;

    int width = 0, height = 0;
    GetRenderWindowSize(&width, &height);

    if (center)
    {
        const SDL_DisplayID display = SDL_GetDisplayForWindow(s_pWindow);
        SetDimensions(width, height, SDL_WINDOWPOS_CENTERED_DISPLAY(display), SDL_WINDOWPOS_CENTERED_DISPLAY(display));
    }
    else
    {
        SetDimensions(width, height, s_x, s_y);
    }
}

void GameWindow::SetDimensions(int w, int h, int x, int y)
{
    if (s_pWindow != nullptr)
        LOGF_UTILITY("Window: {}x{}", w, h);

    s_width = w;
    s_height = h;
    s_x = x;
    s_y = y;

    SDL_SetWindowSize(s_pWindow, w, h);
    SDL_ResizeEvent(s_pWindow, w, h);

    SDL_SetWindowPosition(s_pWindow, x, y);
    SDL_MoveEvent(s_pWindow, x, y);
}

void GameWindow::ResetDimensions()
{
    s_x = SDL_WINDOWPOS_CENTERED;
    s_y = SDL_WINDOWPOS_CENTERED;
    GetRenderWindowSize(&s_width, &s_height);

    Config::WindowX = s_x;
    Config::WindowY = s_y;
    Config::WindowWidth = s_width;
    Config::WindowHeight = s_height;
}

SDL_WindowFlags GameWindow::GetWindowFlags()
{
    // Not resizable: in windowed mode the window always has the render resolution's size (changed
    // by the resolution setting, see SetRenderSize).
    SDL_WindowFlags flags = SDL_WINDOW_HIDDEN | SDL_WINDOW_HIGH_PIXEL_DENSITY;

    if (Config::Fullscreen)
        flags |= SDL_WINDOW_FULLSCREEN;

#ifdef SDL_VULKAN_ENABLED
    flags |= SDL_WINDOW_METAL;
#endif

    return flags;
}

// SDL3 identifies displays by ID; the configuration and the menu keep using the index (as with SDL2).
static std::vector<SDL_DisplayID> GetDisplayIDs()
{
    int count = 0;
    SDL_DisplayID* displays = SDL_GetDisplays(&count);

    std::vector<SDL_DisplayID> result;

    if (displays == nullptr)
    {
        LOGF_ERROR("Failed to get displays: {}", SDL_GetError());
        return result;
    }

    result.assign(displays, displays + count);
    SDL_free(displays);

    return result;
}

static SDL_DisplayID GetDisplayID(int displayIndex)
{
    auto displays = GetDisplayIDs();

    if (displayIndex < 0 || displayIndex >= (int)displays.size())
        return 0;

    return displays[displayIndex];
}

int GameWindow::GetDisplayCount()
{
    auto result = (int)GetDisplayIDs().size();

    return result > 0 ? result : 1;
}

int GameWindow::GetDisplay()
{
    auto display = SDL_GetDisplayForWindow(s_pWindow);
    auto displays = GetDisplayIDs();

    for (int i = 0; i < (int)displays.size(); i++)
    {
        if (displays[i] == display)
            return i;
    }

    return 0;
}

void GameWindow::SetDisplay(int displayIndex)
{
    if (!IsFullscreen())
        return;

    if (GetDisplay() == displayIndex)
        return;

    s_isChangingDisplay = true;

    SDL_Rect bounds;

    if (SDL_GetDisplayBounds(GetDisplayID(displayIndex), &bounds))
    {
        SetFullscreen(false);
        SetDimensions(bounds.w, bounds.h, bounds.x, bounds.y);
        SetFullscreen(true);
    }
    else
    {
        ResetDimensions();
    }
}

std::vector<SDL_DisplayMode> GameWindow::GetDisplayModes(bool ignoreInvalidModes, bool ignoreRefreshRates)
{
    auto result = std::vector<SDL_DisplayMode>();
    auto uniqueResolutions = std::set<std::pair<int, int>>();
    auto displayID = GetDisplayID(GetDisplay());

    int modeCount = 0;
    SDL_DisplayMode** modes = SDL_GetFullscreenDisplayModes(displayID, &modeCount);

    if (modes == nullptr)
        return result;

    const SDL_DisplayMode* desktopMode = SDL_GetDesktopDisplayMode(displayID);

    for (int i = modeCount - 1; i >= 0; i--)
    {
        const SDL_DisplayMode& mode = *modes[i];

        if (ignoreInvalidModes)
        {
            if (mode.w < MIN_WIDTH || mode.h < MIN_HEIGHT)
                continue;

            if (desktopMode != nullptr && (mode.w >= desktopMode->w || mode.h >= desktopMode->h))
                continue;
        }

        if (ignoreRefreshRates)
        {
            auto res = std::make_pair(mode.w, mode.h);

            if (uniqueResolutions.find(res) == uniqueResolutions.end())
            {
                uniqueResolutions.insert(res);
                result.push_back(mode);
            }
        }
        else
        {
            result.push_back(mode);
        }
    }

    SDL_free(modes);

    return result;
}

int GameWindow::FindNearestDisplayMode()
{
    auto result = -1;
    auto displayModes = GetDisplayModes();
    auto currentDiff = std::numeric_limits<int>::max();

    for (int i = 0; i < displayModes.size(); i++)
    {
        auto& mode = displayModes[i];

        auto widthDiff = abs(mode.w - s_width);
        auto heightDiff = abs(mode.h - s_height);
        auto totalDiff = widthDiff + heightDiff;

        if (totalDiff < currentDiff)
        {
            currentDiff = totalDiff;
            result = i;
        }
    }

    return result;
}

bool GameWindow::IsPositionValid()
{
    auto displays = GetDisplayIDs();

    for (auto display : displays)
    {
        SDL_Rect bounds;

        if (SDL_GetDisplayBounds(display, &bounds))
        {
            auto x = s_x;
            auto y = s_y;

            if (SDL_WINDOWPOS_ISCENTERED(x))
                x = bounds.w / 2 - s_width / 2;

            if (SDL_WINDOWPOS_ISCENTERED(y))
                y = bounds.h / 2 - s_height / 2;

            if (x >= bounds.x && x < bounds.x + bounds.w &&
                y >= bounds.y && y < bounds.y + bounds.h)
            {
                return true;
            }
        }
    }

    return false;
}
