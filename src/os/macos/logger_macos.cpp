#include <os/logger.h>
#include <TargetConditionals.h>
#include <atomic>
#include <chrono>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <execinfo.h>
#include <mutex>
#include <string>
#include <thread>
#include <unistd.h>
#include <pthread.h>
extern pthread_t g_mainPthread;

extern std::atomic<uint64_t> g_profReads;
extern std::atomic<uint64_t> g_profReadBytes;
extern std::atomic<uint64_t> g_profFrames;

static std::mutex g_logMutex;
static FILE* g_logFile = nullptr;
static std::atomic<bool> g_heartbeatStarted{ false };


static void SigUsr1Backtrace(int)
{
    if (g_logFile)
    {
        const char msg[] = "\n=== MAIN THREAD LIVE BACKTRACE ===\n";
        (void)write(fileno(g_logFile), msg, sizeof(msg) - 1);
        void* frames[48];
        int count = backtrace(frames, 48);
        backtrace_symbols_fd(frames, count, fileno(g_logFile));
        const char end[] = "=== END BACKTRACE ===\n";
        (void)write(fileno(g_logFile), end, sizeof(end) - 1);
    }
}

static void CrashHandler(int sig)
{
    if (g_logFile)
    {
        fprintf(g_logFile, "\n=== CRASH SIGNAL %d ===\n", sig);
        void* frames[64];
        int count = backtrace(frames, 64);
        backtrace_symbols_fd(frames, count, fileno(g_logFile));
        fflush(g_logFile);
    }
    signal(sig, SIG_DFL);
    raise(sig);
}

static bool IsPerfLogEnabled()
{
#if defined(TARGET_OS_IPHONE) && TARGET_OS_IPHONE
    static int s_enabled = -1;
    if (s_enabled < 0)
    {
        const char* home = getenv("HOME");
        std::string flagPath = home ? (std::string(home) + "/Documents/enable_perf.txt") : "enable_perf.txt";
        s_enabled = (access(flagPath.c_str(), F_OK) == 0) ? 1 : 0;
    }
    return s_enabled == 1;
#else
    return true;
#endif
}

static FILE* LogFileLocked()
{
    if (!IsPerfLogEnabled()) return nullptr;
    if (!g_logFile)
    {
        const char* home = getenv("HOME");
#if defined(TARGET_OS_IPHONE) && TARGET_OS_IPHONE
        std::string path = home ? (std::string(home) + "/Documents/perf.log") : "perf.log";
#else
        std::string path = home ? (std::string(home) + "/Downloads/perf.log") : "perf.log";
#endif
        g_logFile = fopen(path.c_str(), "w");
        if (g_logFile)
        {
            dup2(fileno(g_logFile), STDERR_FILENO);
            setvbuf(stderr, nullptr, _IONBF, 0);
            signal(SIGSEGV, CrashHandler);
            signal(SIGABRT, CrashHandler);
            signal(SIGBUS, CrashHandler);
            signal(SIGUSR1, SigUsr1Backtrace);
        }
    }
    return g_logFile;
}

void os::logger::Init()
{
    {
        std::lock_guard lock(g_logMutex);
        if (FILE* f = LogFileLocked())
        {
            fprintf(f, "[Perf] Clean Metal build started\n");
            fflush(f);
        }
    }
    if (IsPerfLogEnabled() && !g_heartbeatStarted.exchange(true))
    {
        std::thread([] {
            uint64_t pr = 0, pb = 0, pf = 0;
            for (int t = 1; t <= 30; ++t)
            {
                std::this_thread::sleep_for(std::chrono::seconds(4));
                uint64_t r = g_profReads.load(std::memory_order_relaxed);
                uint64_t b = g_profReadBytes.load(std::memory_order_relaxed);
                uint64_t fr = g_profFrames.load(std::memory_order_relaxed);
                std::lock_guard lock(g_logMutex);
                if (FILE* f = LogFileLocked())
                {
                    fprintf(f, "[Tick %ds] frames=%llu (+%llu) reads=%llu (+%llu) readMB=%.1f (+%.1f)\n",
                        t * 4, fr, fr - pf, r, r - pr, b / 1048576.0, (b - pb) / 1048576.0);
                    fflush(f);
                }
                static int s_stallCount = 0;
                static int s_dumps = 0;
                bool stalled = (fr > 0 && fr == pf) || (r > 3000 && r == pr);
                if (stalled) {
                    if (++s_stallCount >= 2 && s_dumps < 2 && g_mainPthread != nullptr) {
                        ++s_dumps;
                        s_stallCount = 0;
                        pthread_kill(g_mainPthread, SIGUSR1);
                    }
                } else {
                    s_stallCount = 0;
                }
                pr = r; pb = b; pf = fr;
            }
        }).detach();
    }
}

void os::logger::Log(const std::string_view str, ELogType type, const char* func)
{
#if defined(TARGET_OS_IPHONE) && TARGET_OS_IPHONE
    if (type != ELogType::Error &&
        str.find("frame stats") == std::string_view::npos &&
        str.find("precompiled") == std::string_view::npos &&
        str.find("profile") == std::string_view::npos &&
        str.find(" ms ") == std::string_view::npos &&
        str.find("draws flushed") == std::string_view::npos)
        return;
#else
    const char* env = getenv("RELIBERTY_LOG");
    if (!env || env[0] != '1') return;
#endif
    std::lock_guard lock(g_logMutex);
    if (FILE* file = LogFileLocked())
    {
        if (func)
            fmt::println(file, "[{}] {}", func, str);
        else
            fmt::println(file, "{}", str);
        fflush(file);
    }
}
