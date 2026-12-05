#pragma once

#include <atomic>
#include <cstdint>
#include <filesystem>
#include <string>
#include <utility>
#include <vector>

namespace Builder
{
    using Environment = std::vector<std::pair<std::string, std::string>>;

    // Runs argv (argv[0]: a path, or a name looked up in PATH) and waits for it. Its stdout and
    // stderr are appended to `log`; `env` adds or replaces environment variables. When `cancel`
    // is set while it runs, the program and what it started are stopped. Returns the exit code,
    // or -1 when the program could not be started.
    int RunProcess(const std::vector<std::string>& argv, const std::filesystem::path& log, const Environment& env = {},
        const std::atomic<bool>* cancel = nullptr);

    // Starts `program` in `directory` without waiting for it, detached from this process (it
    // keeps running when the builder exits). Returns false when it could not be started.
    bool StartDetached(const std::filesystem::path& program, const std::filesystem::path& directory);

    // The directory of the running executable.
    std::filesystem::path ExecutableDirectory();

    // Installed memory in bytes (0 when unknown).
    uint64_t PhysicalMemory();
}
