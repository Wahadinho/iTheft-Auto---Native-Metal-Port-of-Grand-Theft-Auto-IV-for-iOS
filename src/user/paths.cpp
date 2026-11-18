#include "paths.h"
#include <os/process.h>

std::filesystem::path g_executableRoot = os::process::GetExecutableRoot();

static std::filesystem::path g_gameFilesOverride;

bool CheckPortable()
{
    return std::filesystem::exists(g_executableRoot / "portable.txt");
}

static std::filesystem::path XdgDirectory(const char* variable, const char* fallback)
{
    if (const char* value = getenv(variable); value != nullptr && value[0] == '/')
        return value;

    const char* home = getenv("HOME");
    if (home == nullptr)
        home = getpwuid(getuid())->pw_dir;
    return std::filesystem::path(home) / fallback;
}

const std::filesystem::path& GetConfigPath()
{
    static const std::filesystem::path path = CheckPortable() ? g_executableRoot : XdgDirectory("XDG_CONFIG_HOME", ".config") / USER_DIRECTORY;
    return path;
}

const std::filesystem::path& GetUserPath()
{
    static const std::filesystem::path path = CheckPortable() ? g_executableRoot : XdgDirectory("XDG_DATA_HOME", ".local/share") / USER_DIRECTORY;
    return path;
}

void SetGameFilesOverride(const std::filesystem::path& path)
{
    g_gameFilesOverride = path;
}

std::vector<std::filesystem::path> GetGameFilesSearchPaths()
{
    std::vector<std::filesystem::path> paths;
    if (!g_gameFilesOverride.empty())
        paths.push_back(g_gameFilesOverride);
    if (const char* value = getenv("RELIBERTY_GAMEFILES"); value != nullptr && value[0] != '\0')
        paths.push_back(value);
    paths.push_back(g_executableRoot / "gamefiles");
    paths.push_back(XdgDirectory("XDG_DATA_HOME", ".local/share") / USER_DIRECTORY / "gamefiles");
    return paths;
}

const std::filesystem::path& GetGameFilesPath()
{
    static const std::filesystem::path path = []
    {
        std::error_code ec;
        for (const auto& candidate : GetGameFilesSearchPaths())
        {
            if (std::filesystem::exists(candidate / "default.xex", ec))
                return std::filesystem::canonical(candidate, ec);
        }
        return std::filesystem::path();
    }();
    return path;
}
