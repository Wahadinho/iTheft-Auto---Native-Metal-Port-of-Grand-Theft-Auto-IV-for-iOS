#pragma once

#include <cstdint>

// Host settings (display, mouse) in the game's own pause menu: Pause > Game > PC settings, a screen set up in
// frontend_menus.xml by kernel/io/rpf_overlay.cpp (the Display list does not scroll, has no room
// for them and ignores jump options). Each row borrows a menu setting slot the 360 game never reads (its value array,
// prefs[] at kPrefsAddress): outside that screen the slots are kept at the current host values, so
// the menu always shows them; on it a changed slot is the player's choice and is applied to the
// host configuration (and saved).
namespace GameMenuSettings
{
    inline constexpr uint32_t kPrefsAddress = 0x82BEC638; // int32 BE prefs[125], indexed by PREF_* id

    // GXT key of the Game row that opens the screen, also its title.
    inline constexpr const char* kScreenTitle = "RL_GFX";
    // The screen: a multiplayer one single player never shows, its rows replaced.
    inline constexpr const char* kScreen = "SCR_NETWORK_GAME";

    struct Row
    {
        const char* label;       // GXT key of the row
        const char* labelText;   // its English text
        const char* pref;        // PREF_* name of the borrowed slot (frontend_menus.xml)
        uint32_t prefId;         // its index in prefs[]
        const char* valueList;   // MENU_DISPLAY_* value list
        uint32_t count;          // number of values
    };

    // The rows, in menu order.
    const Row* Rows(uint32_t* count);

    // Value list definitions added to <sMenuDisplayValue>: (list, GXT keys of its values) and the
    // GXT keys' English texts. Lists already in the game (MENU_DISPLAY_ON_OFF) are not included.
    struct ValueList { const char* name; const char* const* keys; uint32_t count; };
    const ValueList* ValueLists(uint32_t* count);
    struct Text { const char* key; const char* text; };
    const Text* Texts(uint32_t* count);

    // Called with every XamInputGetState (the game's input thread): keeps the slots in sync and
    // applies changes made on the settings screen (settingsScreen: its index in the current-screen
    // global, see RpfOverlay::MenuScreens).
    void Poll(int32_t currentScreen, int32_t settingsScreen);

    // D-pad buttons to add to the pad state (after any replay): the taps that make the game redraw
    // the list when the screen is entered (see Poll).
    uint16_t InjectedButtons();

    // Called on the main thread (SDL pump): window changes and saving the configuration.
    void ApplyOnMainThread();
}
