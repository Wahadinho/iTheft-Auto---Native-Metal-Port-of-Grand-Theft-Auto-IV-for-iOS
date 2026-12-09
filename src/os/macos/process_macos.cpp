#include <os/process.h>
#include <mach-o/dyld.h>
#include <signal.h>
#include <unistd.h>
#include <climits>

std::filesystem::path os::process::GetExecutablePath()
{
    char exePath[PATH_MAX] = {};
    uint32_t size = sizeof(exePath);
    if (_NSGetExecutablePath(exePath, &size) == 0)
    {
        std::error_code ec;
        auto canonical = std::filesystem::canonical(exePath, ec);
        if (!ec)
            return canonical;
        return std::filesystem::path(std::u8string_view((const char8_t*)(exePath)));
    }
    return std::filesystem::path();
}

std::filesystem::path os::process::GetExecutableRoot()
{
    return GetExecutablePath().remove_filename();
}

std::filesystem::path os::process::GetWorkingDirectory()
{
    char cwd[PATH_MAX] = {};
    char* res = getcwd(cwd, sizeof(cwd));
    if (res != nullptr)
        return std::filesystem::path(std::u8string_view((const char8_t*)(cwd)));
    return std::filesystem::path();
}

bool os::process::SetWorkingDirectory(const std::filesystem::path& path)
{
    return chdir(path.c_str()) == 0;
}

bool os::process::StartProcess(const std::filesystem::path& path, const std::vector<std::string>& args, std::filesystem::path work)
{
#if defined(TARGET_OS_IPHONE) && TARGET_OS_IPHONE
    return false;
#else
    pid_t pid = fork();
    if (pid < 0)
        return false;

    if (pid == 0)
    {
        setsid();
        if (!work.empty())
        {
            std::u8string workU8 = work.u8string();
            chdir((const char*)(workU8.c_str()));
        }
        std::u8string pathU8 = path.u8string();
        std::vector<char*> argStrs;
        argStrs.push_back((char*)(pathU8.c_str()));
        for (const std::string& arg : args)
            argStrs.push_back((char*)(arg.c_str()));
        argStrs.push_back(nullptr);
        execvp((const char*)(pathU8.c_str()), argStrs.data());
        raise(SIGKILL);
    }
    return true;
#endif
}

void os::process::CheckConsole()
{
    g_consoleVisible = true;
}

void os::process::ShowConsole()
{
}
