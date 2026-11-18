#pragma once

#include <cstdint>

// reliberty's own menu, on top of the game: Esc on the keyboard or the Guide/Home button on a pad
// (neither is used by the game). While it is open the game gets no input.
namespace SystemMenu
{
    // The Guide button in XAMINPUT_GAMEPAD::wButtons (unused by the console's public bits). The
    // pad driver sets it; XamInputGetState removes it before the game sees the state.
    inline constexpr uint16_t kGuideButton = 0x0400;

    bool IsOpen();

    // Keyboard (main thread, from the window's key events).
    void OnKeyDown(int sdlKeycode, bool repeat);

    // Pad state as polled for the game (any thread). Returns true while the menu has the input.
    bool OnPad(uint16_t buttons);

    // Draws the menu (imgui, on the presenting thread).
    void Draw();
}
