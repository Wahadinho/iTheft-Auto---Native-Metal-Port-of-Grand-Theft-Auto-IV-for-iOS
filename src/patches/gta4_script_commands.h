#pragma once

#include <cstdint>
#include <string_view>

namespace ScriptCommands
{
    // The game's hash of a script command or model name (joaat, lower case, '\' as '/').
    uint32_t Hash(std::string_view name);

    // Guest address of the handler of the script command with this name, 0 if the game has not
    // registered it (yet).
    uint32_t Find(std::string_view name);
}
