#pragma once

#include <array>
#include <cstdint>
#include <cstring>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace ScriptCommands
{
    // The game's hash of a script command or model name (joaat, lower case, '\' as '/').
    uint32_t Hash(std::string_view name);

    // Guest address of the handler of the script command with this name, 0 if the game has not
    // registered it (yet).
    uint32_t Find(std::string_view name);

    // Runs f on the game thread at the next script update (the WAIT hook), where the functions
    // below may be called. Any thread.
    void Post(std::function<void()> f);

    // Game thread only, from Post or the update hook (gta4_cheats.cpp).

    constexpr uint32_t kMaxArgs = 32;

    struct Arg
    {
        enum class Kind { Value, OutInt, OutFloat, String, Ref } kind = Kind::Value; // Ref: pointer to a slot holding value
        uint32_t value = 0;
        std::string text; // String: the text; Out*: the name to keep the value as (optional)
    };

    struct Result
    {
        uint32_t value = 0;
        std::array<uint32_t, kMaxArgs> outs{};
    };

    inline float AsFloat(uint32_t bits)
    {
        float value;
        memcpy(&value, &bits, sizeof(value));
        return value;
    }

    inline uint32_t FloatBits(float value)
    {
        uint32_t bits;
        memcpy(&bits, &value, sizeof(bits));
        return bits;
    }

    inline Arg Int(uint32_t value) { return { Arg::Kind::Value, value }; }
    inline Arg Float(float value) { return { Arg::Kind::Value, FloatBits(value) }; }
    inline Arg Out() { return { Arg::Kind::OutInt }; }
    inline Arg Ref(uint32_t value) { return { Arg::Kind::Ref, value }; }

    // Runs a command, logging why it couldn't (unknown command).
    bool Run(std::string_view name, const std::vector<Arg>& args, Result& result);
    bool Run(std::string_view name, const std::vector<Arg>& args);

    // The player's index, ped handle, and the car the ped is in (0 on foot).
    bool PlayerId(uint32_t& id);
    bool PlayerPed(uint32_t& ped);
    uint32_t PlayerCar(uint32_t ped);

    // Moves the player (or the car the player is in) and loads the scene there; without z the
    // ground is searched for (up to 15 s).
    void TeleportTo(float x, float y, std::optional<float> z, std::optional<float> heading);
    // True while a teleport's ground search or a spawn is pending.
    bool Busy();

    // The shortcuts of the live files: "<hh> <mm> [freeze]" / "release", a weather name / 0-7 /
    // "release", "<model> [drive]" (car) or "<model> [ped type]" (ped).
    void Time(const std::string& text);
    void Weather(const std::string& text);
    void QueueSpawn(bool car, const std::string& text);
    // The handle of the last car spawned, 0 if none.
    uint32_t LastSpawnedCar();

    // FORCE_WEATHER_NOW / GET_CURRENT_WEATHER values.
    constexpr std::array<const char*, 8> kWeathers = { "extrasunny", "sunny", "sunny_windy", "cloudy", "rain", "drizzle", "foggy", "lightning" };
}
