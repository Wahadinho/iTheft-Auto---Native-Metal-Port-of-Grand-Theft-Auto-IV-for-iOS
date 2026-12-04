#pragma once

#include <filesystem>
#include <string>
#include <utility>
#include <vector>

namespace Builder
{
    using Environment = std::vector<std::pair<std::string, std::string>>;

    // Runs argv (argv[0]: a path, or a name looked up in PATH) and waits for it. Its stdout and
    // stderr are appended to `log`; `env` adds or replaces environment variables. Returns the exit
    // code, or -1 when the program could not be started.
    int RunProcess(const std::vector<std::string>& argv, const std::filesystem::path& log, const Environment& env = {});

    // The directory of the running executable.
    std::filesystem::path ExecutableDirectory();
}
