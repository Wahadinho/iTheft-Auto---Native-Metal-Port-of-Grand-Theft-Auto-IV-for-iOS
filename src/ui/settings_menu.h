#pragma once

#include <cstdint>
#include <string>
#include <string_view>

union SDL_Event;

// PC settings (issue #69): a full-screen ImGui window with the host settings, opened from the
// pause menu (Pause > Game > PC settings, see user/game_menu_settings.h). Tabs: Graphics, Keymap
// (every keyboard / mouse binding, [KeyboardMouse] Key_*), Mouse & gyro, Cheats. Changes apply at
// once and are saved to config.toml.
namespace SettingsMenu
{
    bool IsOpen();
    void SetOpen(bool open);
    // Switches to the tab with this name (Graphics, Keymap, Mouse, Cheats; any case, a prefix will do).
    void ShowTab(std::string_view name);

    // Window_OnSDLEvent, before imgui sees the event: a key or mouse button being assigned, and
    // Esc / Q / E. True when the event was taken (imgui must not see it either).
    bool OnSDLEvent(const SDL_Event* event);
    // Assigns this input ("Space", "Mouse1", ...) to the slot waiting for one, as if pressed (tests).
    void Press(const std::string& input);

    // DrawImGui, between NewFrame and Render.
    void Draw();

    // Called on the main thread (SDL pump): window changes and saving the configuration.
    void ApplyOnMainThread();
}
