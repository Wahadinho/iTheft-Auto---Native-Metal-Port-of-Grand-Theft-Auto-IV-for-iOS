#include "paths.h"
#include <os/process.h>

std::filesystem::path g_executableRoot = os::process::GetExecutableRoot();

static std::filesystem::path g_gameFilesOverride;

bool CheckPortable()
{
    return std::filesystem::exists(g_executableRoot / "portable.txt");
}

#ifdef _WIN32
// FOLDERID_RoamingAppData / FOLDERID_LocalAppData. Inlined so this file does not include shlobj.h.
static const GUID kRoamingAppData = { 0x3EB685DB, 0x65F9, 0x4CF6, { 0xA0, 0x3A, 0xE3, 0xEF, 0x65, 0x72, 0x9F, 0x3D } };
static const GUID kLocalAppData = { 0xF1B32785, 0x6FBA, 0x4FCF, { 0x9D, 0x55, 0x7B, 0x8E, 0x7F, 0x15, 0x70, 0x91 } };

static std::filesystem::path KnownFolder(REFKNOWNFOLDERID id)
{
    PWSTR raw = nullptr;
    std::filesystem::path path;
    if (SUCCEEDED(SHGetKnownFolderPath(id, 0, nullptr, &raw)) && raw != nullptr)
        path = raw;
    CoTaskMemFree(raw);
    return path;
}

static std::filesystem::path ConfigDirectory()
{
    return KnownFolder(kRoamingAppData) / USER_DIRECTORY;
}

static std::filesystem::path DataDirectory()
{
    return KnownFolder(kLocalAppData) / USER_DIRECTORY;
}
#else
static std::filesystem::path XdgDirectory(const char* variable, const char* fallback)
{
    if (const char* value = getenv(variable); value != nullptr && value[0] == '/')
        return value;

    const char* home = getenv("HOME");
    if (home == nullptr)
        home = getpwuid(getuid())->pw_dir;
    return std::filesystem::path(home) / fallback;
}

#if defined(__APPLE__)
#include <TargetConditionals.h>
#endif
static std::filesystem::path ConfigDirectory()
{
#if defined(TARGET_OS_IPHONE) && TARGET_OS_IPHONE
    if (const char* h = getenv("HOME"); h && *h) return std::filesystem::path(h) / "Documents" / "config";
#endif
    return XdgDirectory("XDG_CONFIG_HOME", ".config") / USER_DIRECTORY;
}
static std::filesystem::path DataDirectory()
{
#if defined(TARGET_OS_IPHONE) && TARGET_OS_IPHONE
    if (const char* h = getenv("HOME"); h && *h) return std::filesystem::path(h) / "Documents";
#endif
    return XdgDirectory("XDG_DATA_HOME", ".local/share") / USER_DIRECTORY;
}
#endif

const std::filesystem::path& GetConfigPath()
{
    static const std::filesystem::path path = CheckPortable() ? g_executableRoot : ConfigDirectory();
    return path;
}

const std::filesystem::path& GetUserPath()
{
    static const std::filesystem::path path = CheckPortable() ? g_executableRoot : DataDirectory();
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
#if defined(TARGET_OS_IPHONE) && TARGET_OS_IPHONE
    paths.push_back(DataDirectory() / "game");
    paths.push_back(DataDirectory() / "gamefiles");
    paths.push_back(DataDirectory());
#endif
    paths.push_back(g_executableRoot / "gamefiles");
    paths.push_back(DataDirectory() / "gamefiles");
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
