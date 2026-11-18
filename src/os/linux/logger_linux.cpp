#include <os/logger.h>

#include <cstdio>

void os::logger::Init()
{
    // Line-buffer stdout so logs redirected to a file are complete even if the game is killed.
    setvbuf(stdout, nullptr, _IOLBF, 0);
}

void os::logger::Log(const std::string_view str, ELogType type, const char* func)
{
    if (func)
    {
        fmt::println("[{}] {}", func, str);
    }
    else
    {
        fmt::println("{}", str);
    }
}
