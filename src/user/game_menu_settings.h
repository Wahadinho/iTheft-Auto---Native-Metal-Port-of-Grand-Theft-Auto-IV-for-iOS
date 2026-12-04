#pragma once

#include <cstdint>

// Pause > Game > PC settings: a row of the game's own Game menu (added by kernel/io/rpf_overlay.cpp,
// right before "Exit to <platform>") that jumps to a screen single player never shows. Entering
// that screen opens the ImGui settings window (ui/settings_menu.h) over it; closing the window
// puts the game back on the Game screen.
namespace GameMenuSettings
{
    // GXT key of the Game row that opens the screen, also its title.
    inline constexpr const char* kScreenTitle = "RL_GFX";
    // The screen: a multiplayer one single player never shows, its rows replaced.
    inline constexpr const char* kScreen = "SCR_NETWORK_GAME";

    // The GXT keys' English texts.
    struct Text { const char* key; const char* text; };
    const Text* Texts(uint32_t* count);

    // Called with every XamInputGetState (the game's input thread): opens the settings window
    // when the screen is entered, and returns to the Game screen when it has closed
    // (settingsScreen, gameScreen: their indices in the current-screen global, see
    // RpfOverlay::MenuScreens).
    void Poll(int32_t currentScreen, int32_t settingsScreen, int32_t gameScreen);
}
