#pragma once

#include <cstdint>
#include <string_view>

// The cheats menu (issue #53): an ImGui window over the game, opened with F5 ([Cheats]
// CheatsMenuKey) when [Cheats] CheatsMenu = true. While open it takes the pad, keyboard and mouse
// from the game (ui/imgui_menu.h). The actions are in patches/gta4_cheats.cpp.
namespace CheatsMenu
{
    bool IsOpen();
    void SetOpen(bool open);
    // Switches to the tab with this name (Teleport, Misc, Weapons, Vehicles; any case).
    void ShowTab(std::string_view name);

    // Window_OnSDLEvent: the open/close key. True when the event was taken.
    bool OnKeyDown(int32_t key, bool repeat);

    // DrawImGui, between NewFrame and Render.
    void Draw();
}
