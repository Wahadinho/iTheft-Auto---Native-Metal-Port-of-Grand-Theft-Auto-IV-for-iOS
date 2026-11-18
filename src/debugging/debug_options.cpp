#include "debug_options.h"

#ifdef RELIBERTY_DEBUG_TOOLS

#include <cctype>
#include <cstdlib>
#include <string>
#include <unordered_map>
#include <toml++/toml.hpp>
#include <user/paths.h>

namespace Debug
{
    // The [Debug] table of config.toml, keys upper-cased, read once on first use.
    static const std::unordered_map<std::string, std::string>& ConfigValues()
    {
        static const std::unordered_map<std::string, std::string> values = []
        {
            std::unordered_map<std::string, std::string> result;
            try
            {
                const auto path = GetConfigPath() / "config.toml";
                std::error_code ec;
                if (!std::filesystem::exists(path, ec))
                    return result;

                auto config = toml::parse_file(path.string());
                if (auto* table = config["Debug"].as_table())
                {
                    for (auto&& [key, node] : *table)
                    {
                        std::string name(key.str());
                        for (auto& c : name)
                            c = char(std::toupper(static_cast<unsigned char>(c)));

                        if (auto b = node.value<bool>())
                        {
                            if (*b)
                                result[name] = "1";
                        }
                        else if (auto i = node.value<int64_t>())
                            result[name] = std::to_string(*i);
                        else if (auto d = node.value<double>())
                            result[name] = std::to_string(*d);
                        else if (auto s = node.value<std::string>())
                            result[name] = *s;
                    }
                }
            }
            catch (...)
            {
                // A broken config is reported by Config::Load; debug switches just stay off.
            }
            return result;
        }();
        return values;
    }

    const char* Get(const char* name)
    {
        const std::string variable = std::string("RELIBERTY_") + name;
        if (const char* value = getenv(variable.c_str()))
            return value;

        const auto& values = ConfigValues();
        if (auto it = values.find(name); it != values.end())
            return it->second.c_str();

        return nullptr;
    }

    const std::filesystem::path& LiveDirectory()
    {
        static const std::filesystem::path directory = []
        {
            std::filesystem::path path;
            if (const char* live = getenv("RELIBERTY_LIVE_DIR"); live != nullptr && live[0] != 0)
                path = std::filesystem::absolute(live);
            else
                path = GetUserPath() / "debug"; // ~/.local/share/reliberty/debug (next to the binary when portable)
            std::error_code ec;
            std::filesystem::create_directories(path, ec);
            // One-shot triggers left over from an earlier run (the directory is on disk).
            for (const char* name : { "screenshot", "screenshot.tmp", "trace", "capture" })
                std::filesystem::remove(path / name, ec);
            return path;
        }();
        return directory;
    }

    std::filesystem::path Live(const char* name)
    {
        return LiveDirectory() / name;
    }
}

#endif
