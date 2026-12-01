#pragma once

#include <cstdint>
#include <string_view>

struct ImFontAtlas;

// The cheats menu (issue #53): an ImGui window over the game, opened with F5 ([Cheats]
// CheatsMenuKey) when [Cheats] CheatsMenu = true. While open it takes the pad, keyboard and mouse
// from the game. The actions are in patches/gta4_cheats.cpp.
namespace CheatsMenu
{
    bool IsOpen();
    void SetOpen(bool open);
    // Switches to the tab with this name (Teleport, Misc, Weapons, Vehicles; any case).
    void ShowTab(std::string_view name);

    // True while the game must not see input: open, and briefly after closing (the key or button
    // that closed it is still down).
    bool BlocksInput();

    // Window_OnSDLEvent: the open/close key. True when the event was taken.
    bool OnKeyDown(int32_t key, bool repeat);

    // XamInputGetState: the pad as read (XAMINPUT_GAMEPAD_* buttons, left stick), before the
    // game's copy is cleared.
    void SetPad(uint16_t buttons, int16_t leftX, int16_t leftY);

    // CreateImGuiBackend, before the atlas is built.
    void AddFonts(ImFontAtlas* atlas);

    // DrawImGui: before ImGui::NewFrame (pad input), and between NewFrame and Render.
    void BeginFrame();
    void Draw();
}
