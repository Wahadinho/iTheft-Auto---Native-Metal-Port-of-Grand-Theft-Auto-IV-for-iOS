// Script commands from the host (issue #51).
//
// Mission scripts drive the game through ~2700 named commands (SET_CHAR_COORDINATES,
// FORCE_WEATHER_NOW, CREATE_CAR, ...). At startup the game registers each one by the hash of its
// name: sub_827D6C90(name, handler) for the game commands and sub_827D76F8 for the VM's own
// (WAIT, ...) hash the name with sub_827D8498 (joaat, see Hash) and insert { hash, handler } into
// the table at 0x830F4FE0 with sub_827D7F48(table, hash, handler). Overriding the insert records
// every handler, so a command can be looked up by name.
//
// A handler takes one argument, the call context: +0 pointer to the return value, +4 argument
// count, +8 pointer to the arguments (4 bytes each: ints, floats, handles, guest pointers for
// out parameters and strings). Commands touch the world, so they must run on the game thread
// while a script runs: they are called from the handler of WAIT (0x827D4F00), which every
// script calls once per update, before the wait itself.
//
// Live file `script_cmd` (dev builds): one command per line, run in order at the next WAIT and
// reported in the log and `script_cmd.out`. Arguments:
//   12, -3, 0x1F, true/false   ints          1.5, -0.25, 3e2      floats (a '.' or exponent)
//   "text"                     guest string  #infernus            hash of a name (models)
//   @player, @playerid         the player's ped handle / player index
//   &i, &f [:name]             out parameter (int / float); the value is reported, and with
//                              :name kept for later lines as $name
//   $name                      a value kept by an earlier out parameter
// Arguments are not checked against the command: a missing out parameter makes the command
// write to guest address 0. Extra argument slots read as 0. Lines starting with # are comments.

#include <stdafx.h>
#include "gta4_script_commands.h"
#include <cpu/guest_stack_var.h>
#include <kernel/function.h>
#include <kernel/memory.h>
#include <os/logger.h>
#include <array>
#include <chrono>
#include <fstream>
#include <mutex>
#include <sstream>
#include <unordered_map>

namespace
{
    constexpr uint32_t kCommandTable = 0x830F4FE0;

    std::mutex g_mutex;
    std::unordered_map<uint32_t, uint32_t> g_handlers; // name hash -> guest handler

    // Guest block for one call, on the guest stack: return value, call context, arguments, out
    // parameter slots and strings.
    constexpr uint32_t kMaxArgs = 32;
    constexpr uint32_t kReturn = 0x000;
    constexpr uint32_t kContext = 0x010;
    constexpr uint32_t kArgs = 0x040;
    constexpr uint32_t kOuts = kArgs + kMaxArgs * 4;
    constexpr uint32_t kStrings = kOuts + kMaxArgs * 4;
    constexpr uint32_t kBlockSize = 0x400;

    struct Arg
    {
        enum class Kind { Value, OutInt, OutFloat, String } kind = Kind::Value;
        uint32_t value = 0;
        std::string text; // String: the text; Out*: the name to keep the value as (optional)
    };

    struct Result
    {
        uint32_t value = 0;
        std::array<uint32_t, kMaxArgs> outs{};
    };

    void Write32(uint8_t* host, uint32_t value)
    {
        *reinterpret_cast<be<uint32_t>*>(host) = value;
    }

    uint32_t Read32(const uint8_t* host)
    {
        return *reinterpret_cast<const be<uint32_t>*>(host);
    }

    float AsFloat(uint32_t bits)
    {
        float value;
        memcpy(&value, &bits, sizeof(value));
        return value;
    }

    uint32_t FloatBits(float value)
    {
        uint32_t bits;
        memcpy(&bits, &value, sizeof(bits));
        return bits;
    }

    // Calls a handler with the arguments; game thread, inside a recompiled function.
    bool Call(uint32_t handler, const std::vector<Arg>& args, Result& result, std::string& error)
    {
        if (args.size() > kMaxArgs)
        {
            error = fmt::format("more than {} arguments", kMaxArgs);
            return false;
        }
        guest_stack_var<std::array<uint8_t, kBlockSize>, false> block;
        uint8_t* host = block.get()->data();
        memset(host, 0, kBlockSize);
        const uint32_t guest = g_memory.MapVirtual(host);
        uint32_t strings = kStrings;
        for (size_t i = 0; i < args.size(); i++)
        {
            const Arg& arg = args[i];
            uint32_t value = arg.value;
            if (arg.kind == Arg::Kind::OutInt || arg.kind == Arg::Kind::OutFloat)
            {
                value = guest + kOuts + uint32_t(i) * 4;
            }
            else if (arg.kind == Arg::Kind::String)
            {
                const uint32_t size = uint32_t(arg.text.size()) + 1;
                if (strings + size > kBlockSize)
                {
                    error = "strings too long";
                    return false;
                }
                memcpy(host + strings, arg.text.c_str(), size);
                value = guest + strings;
                strings = (strings + size + 3) & ~3u;
            }
            Write32(host + kArgs + i * 4, value);
        }
        Write32(host + kContext + 0, guest + kReturn);
        Write32(host + kContext + 4, uint32_t(args.size()));
        Write32(host + kContext + 8, guest + kArgs);
        GuestToHostFunction<void>(handler, guest + kContext);
        result.value = Read32(host + kReturn);
        for (size_t i = 0; i < args.size(); i++)
            result.outs[i] = Read32(host + kOuts + i * 4);
        return true;
    }

    bool CallByName(std::string_view name, const std::vector<Arg>& args, Result& result, std::string& error)
    {
        const uint32_t handler = ScriptCommands::Find(name);
        if (handler == 0)
        {
            error = fmt::format("unknown command {}", name);
            return false;
        }
        return Call(handler, args, result, error);
    }

    std::vector<std::string> Tokenize(const std::string& line)
    {
        std::vector<std::string> tokens;
        size_t i = 0;
        while (i < line.size())
        {
            if (isspace(static_cast<unsigned char>(line[i])))
            {
                i++;
                continue;
            }
            size_t end = i;
            if (line[i] == '"')
            {
                end = line.find('"', i + 1);
                end = end == std::string::npos ? line.size() : end + 1;
            }
            else
            {
                while (end < line.size() && !isspace(static_cast<unsigned char>(line[end])))
                    end++;
            }
            tokens.push_back(line.substr(i, end - i));
            i = end;
        }
        return tokens;
    }

    // Player index and ped handle, from the game's own commands.
    bool PlayerValue(bool ped, uint32_t& value, std::string& error)
    {
        Result id;
        if (!CallByName("GET_PLAYER_ID", {}, id, error))
            return false;
        if (!ped)
        {
            value = id.value;
            return true;
        }
        Result result;
        if (!CallByName("GET_PLAYER_CHAR", { { Arg::Kind::Value, id.value }, { Arg::Kind::OutInt } }, result, error))
            return false;
        value = result.outs[1];
        return true;
    }

    bool ParseArg(const std::string& token, Arg& arg, const std::unordered_map<std::string, uint32_t>& vars, std::string& error)
    {
        if (token.front() == '"')
        {
            arg.kind = Arg::Kind::String;
            arg.text = token.substr(1, token.size() >= 2 && token.back() == '"' ? token.size() - 2 : std::string::npos);
            return true;
        }
        if (token.front() == '&')
        {
            const size_t colon = token.find(':');
            const std::string type = token.substr(1, colon == std::string::npos ? std::string::npos : colon - 1);
            if (type != "i" && type != "f" && !type.empty())
            {
                error = fmt::format("out parameter {}: &i or &f", token);
                return false;
            }
            arg.kind = type == "f" ? Arg::Kind::OutFloat : Arg::Kind::OutInt;
            if (colon != std::string::npos)
                arg.text = token.substr(colon + 1);
            return true;
        }
        if (token.front() == '#')
        {
            arg.value = ScriptCommands::Hash(std::string_view(token).substr(1));
            return true;
        }
        if (token.front() == '$')
        {
            const auto it = vars.find(token.substr(1));
            if (it == vars.end())
            {
                error = fmt::format("{} is not set", token);
                return false;
            }
            arg.value = it->second;
            return true;
        }
        if (token == "@player" || token == "@playerid")
            return PlayerValue(token == "@player", arg.value, error);
        if (token == "true" || token == "false")
        {
            arg.value = token == "true";
            return true;
        }
        const char* text = token.c_str();
        char* end = nullptr;
        if (token.find_first_of(".eE") != std::string::npos && token.find("0x") == std::string::npos)
        {
            const float value = strtof(text, &end);
            if (*end == '\0')
            {
                arg.value = FloatBits(value);
                return true;
            }
        }
        else
        {
            const long long value = strtoll(text, &end, 0);
            if (*end == '\0')
            {
                arg.value = uint32_t(value);
                return true;
            }
        }
        error = fmt::format("can't read argument {}", token);
        return false;
    }

    // Runs one line of the live file, appending its report.
    void RunLine(const std::string& line, std::unordered_map<std::string, uint32_t>& vars, std::string& report)
    {
        const std::vector<std::string> tokens = Tokenize(line);
        if (tokens.empty() || tokens[0][0] == '#')
            return;
        std::string error;
        std::vector<Arg> args;
        for (size_t i = 1; i < tokens.size() && error.empty(); i++)
            ParseArg(tokens[i], args.emplace_back(), vars, error);

        Result result;
        std::string text = fmt::format("{}", line);
        if (error.empty() && CallByName(tokens[0], args, result, error))
        {
            text += fmt::format(" -> {} ({:g})", int32_t(result.value), AsFloat(result.value));
            for (size_t i = 0; i < args.size(); i++)
            {
                const Arg& arg = args[i];
                if (arg.kind != Arg::Kind::OutInt && arg.kind != Arg::Kind::OutFloat)
                    continue;
                const uint32_t value = result.outs[i];
                if (arg.kind == Arg::Kind::OutFloat)
                    text += fmt::format(", &{} = {:g}", i + 1, AsFloat(value));
                else
                    text += fmt::format(", &{} = {} (0x{:X})", i + 1, int32_t(value), value);
                if (!arg.text.empty())
                {
                    vars[arg.text] = value;
                    text += fmt::format(" as ${}", arg.text);
                }
            }
        }
        else
        {
            text += fmt::format(" -> error: {}", error);
        }
        LOGF_IMPL(Utility, "Script", "{}", text);
        report += text;
        report += '\n';
    }

    void PollLive()
    {
        static auto s_next = std::chrono::steady_clock::time_point{};
        static std::unordered_map<std::string, uint32_t> s_vars;
        const auto now = std::chrono::steady_clock::now();
        if (now < s_next)
            return;
        s_next = now + std::chrono::milliseconds(250);

        std::error_code ec;
        const auto path = Debug::Live("script_cmd");
        if (!std::filesystem::exists(path, ec))
            return;
        std::vector<std::string> lines;
        {
            std::ifstream file(path);
            for (std::string line; std::getline(file, line);)
                lines.push_back(line);
        }
        std::filesystem::remove(path, ec);

        std::string report;
        for (const std::string& line : lines)
            RunLine(line, s_vars, report);
        std::ofstream(Debug::Live("script_cmd.out"), std::ios::trunc) << report;
    }
}

uint32_t ScriptCommands::Hash(std::string_view name)
{
    // sub_827D8498: a leading '"' quotes the name up to the next '"'; results 0 and 1 are moved up.
    size_t i = 0;
    const bool quoted = !name.empty() && name[0] == '"';
    if (quoted)
        i = 1;
    uint32_t hash = 0;
    for (; i < name.size(); i++)
    {
        char c = name[i];
        if (quoted && c == '"')
            break;
        if (c >= 'A' && c <= 'Z')
            c += 'a' - 'A';
        else if (c == '\\')
            c = '/';
        hash += uint32_t(int32_t(int8_t(c)));
        hash += hash << 10;
        hash ^= hash >> 6;
    }
    hash += hash << 3;
    hash ^= hash >> 11;
    hash += hash << 15;
    return hash < 2 ? hash + 2 : hash;
}

uint32_t ScriptCommands::Find(std::string_view name)
{
    std::lock_guard lock(g_mutex);
    const auto it = g_handlers.find(Hash(name));
    return it != g_handlers.end() ? it->second : 0;
}

// The command table insert: record { hash, handler }.
extern "C" PPC_FUNC(__imp__sub_827D7F48);
PPC_FUNC(sub_827D7F48)
{
    const uint32_t table = ctx.r3.u32, hash = ctx.r4.u32, handler = ctx.r5.u32;
    __imp__sub_827D7F48(ctx, base);
    if (table != kCommandTable)
        return;
    std::lock_guard lock(g_mutex);
    g_handlers[hash] = handler;
}

// WAIT: the game thread inside a running script, once per script update.
extern "C" PPC_FUNC(__imp__sub_827D4F00);
PPC_FUNC(sub_827D4F00)
{
    if (Debug::kEnabled)
    {
        // The guest stack blocks are taken from the current context, which must be this one.
        static const bool s_logged = [] { LOGF_IMPL(Utility, "Script", "{} script commands registered", g_handlers.size()); return true; }();
        (void)s_logged;
        if (GetPPCContext() == &ctx)
            PollLive();
    }
    __imp__sub_827D4F00(ctx, base);
}
