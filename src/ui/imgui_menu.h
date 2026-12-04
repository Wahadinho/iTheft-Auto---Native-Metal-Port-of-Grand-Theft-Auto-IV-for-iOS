#pragma once

#include <imgui.h>
#include <cstdint>

// What the ImGui menus (ui/cheats_menu.cpp, ui/settings_menu.cpp) share: the font, the style of
// the game's HUD (black, light grey, Rockstar gold), sized from the viewport height, and the
// pad. While a menu is open the game sees no input (BlocksInput: kernel/xam.cpp clears the pad,
// patches/gta4_controls.cpp releases the keyboard and mouse actions, hid::UpdateMouseCapture
// frees the mouse); the menus take the pad through the game's own mapping (SetPad), so they work
// as the pad does in the game.
namespace ImGuiMenu
{
    constexpr ImVec4 Gold(float alpha = 1.0f)
    {
        return ImVec4(0.96f, 0.69f, 0.0f, alpha);
    }

    // CreateImGuiBackend, before the atlas is built.
    void AddFonts(ImFontAtlas* atlas);

    // XamInputGetState: the pad as read (XAMINPUT_GAMEPAD_* buttons, left stick), before the
    // game's copy is cleared.
    void SetPad(uint16_t buttons, int16_t leftX, int16_t leftY);

    // A menu is open.
    bool AnyOpen();
    // True while the game must not see input: a menu is open, or one closed moments ago (the key
    // or button that closed it is still down).
    bool BlocksInput();
    // A menu closed (starts the BlocksInput grace time).
    void NoteClosed();

    // DrawImGui, before ImGui::NewFrame: the pad as imgui gamepad keys while a menu is open.
    void BeginFrame();
    // A pad button went down this frame (BeginFrame); for LB/RB, Back.
    bool PadPressed(uint16_t button);
    // B went down this frame and imgui does not use it (no active item, no popup).
    bool BackPressed();

    // Menu text height in pixels: 2.2% of the viewport height (at least 16 px) times
    // [Interface] MenuScale.
    float TextSize();

    // Between ImGui::NewFrame and Render, around a menu's windows: its font and style (scaled;
    // the debug overlays keep imgui's default). opaque: a solid background (the settings window
    // covers the game's menu). False (and nothing to pop) when the fonts are missing.
    bool PushStyle(bool opaque);
    void PopStyle();

    // A section heading: gold text on a separator line.
    void Heading(const char* text);
}
