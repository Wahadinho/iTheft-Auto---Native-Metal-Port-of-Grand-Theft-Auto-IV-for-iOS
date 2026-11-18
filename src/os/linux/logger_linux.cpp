#include <os/logger.h>
#include <debugging/debug_options.h>

#include <cstdio>
#include <mutex>

// Dev builds also keep the log in <debug dir>/reliberty.log (rewritten each run), so captures
// ("=" key) can include it even when stdout is a terminal.
static FILE* LogFile()
{
    if constexpr (!Debug::kEnabled)
        return nullptr;
    static FILE* s_file = [] {
        FILE* f = fopen(Debug::Live("reliberty.log").c_str(), "w");
        if (f != nullptr)
            setvbuf(f, nullptr, _IOLBF, 0);
        return f;
    }();
    return s_file;
}

void os::logger::Init()
{
    // Line-buffer stdout so logs redirected to a file are complete even if the game is killed.
    setvbuf(stdout, nullptr, _IOLBF, 0);
}

void os::logger::Log(const std::string_view str, ELogType type, const char* func)
{
    if (func)
        fmt::println("[{}] {}", func, str);
    else
        fmt::println("{}", str);

    if (FILE* file = LogFile())
    {
        static std::mutex s_mutex;
        std::lock_guard lock(s_mutex);
        if (func)
            fmt::println(file, "[{}] {}", func, str);
        else
            fmt::println(file, "{}", str);
    }
}
