#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

// The cheats menu's actions (ui/cheats_menu.cpp draws it). The functions post their work to the
// game thread (ScriptCommands::Post) and may be called from any thread, except Step and
// LoadBookmark.
namespace Cheats
{
    // Game thread, every script update (the WAIT hook in gta4_script_commands.cpp): keeps the
    // toggles applied and runs the dev live file `cheat`.
    void Step();

    // Game thread: teleports to the bookmark with this name (and turns the camera to its view
    // angle, if saved); false if there is none.
    bool LoadBookmark(const std::string& name);

    // Toggles, kept applied while on; off at every start.
    // LockWanted keeps the wanted level where it was when turned on (or as last set), NeverWanted
    // keeps it at 0; turning one on turns the other off.
    enum class Toggle { GodMode, InfiniteAmmo, IndestructibleCars, LockWanted, NeverWanted, Count };
    bool IsOn(Toggle toggle);
    void Set(Toggle toggle, bool on);

    // 0-6 stars, up or down (also the level LockWanted keeps). WantedLevel: as last read, -1
    // before the first read (read while the menu is open).
    void SetWantedLevel(int stars);
    int WantedLevel();
    // The game's own limit (its scripts keep it, e.g. 4 while islands are locked).
    int WantedLimit();

    void SetTime(int hour, int minute, bool freeze);
    void ReleaseTime();
    void SetWeather(int weather); // ScriptCommands::kWeathers
    void ReleaseWeather();

    void MaxAmmo();               // every weapon the player has
    void EquipWeapon(uint32_t id);
    void SpawnVehicle(const std::string& model, bool drive);

    struct Bookmark
    {
        std::string name; // "YYYY-MM-DD hh:mm", " #2" ... for more in the same minute
        float x = 0.0f, y = 0.0f, z = 0.0f, heading = 0.0f;
        std::optional<std::pair<float, float>> view; // follow camera heading, pitch (radians)
    };
    std::vector<Bookmark> Bookmarks();  // as in the file (re-read on every call)
    void SaveBookmark(bool includeView);
    void GoToBookmark(const std::string& name);
    void DeleteBookmark(const std::string& name);

    struct Weapon
    {
        const char* name;
        uint32_t id;    // the scripts' weapon type
        const char* group;
    };
    std::span<const Weapon> Weapons();

    struct VehicleGroup
    {
        const char* name;
        std::span<const char* const> models;
    };
    std::span<const VehicleGroup> Vehicles();
    // False for a model the game doesn't have (checked once, after the first call).
    bool HasModel(const char* model);

    // Commands every option needs, found or not (an option whose commands are missing is greyed out).
    bool Supported(Toggle toggle);

    // The last thing done or failed, for the menu's status line.
    std::string Status();
}
