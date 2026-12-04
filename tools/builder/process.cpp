#include "process.h"

#ifdef _WIN32
#error "reliberty-builder runs on Linux for now; the Windows bundle is phase 3 of issue #72"
#else
#include <fcntl.h>
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>

extern char** environ;
#endif

#include <cerrno>
#include <cstring>

namespace Builder
{
    int RunProcess(const std::vector<std::string>& argv, const std::filesystem::path& log, const Environment& env)
    {
        // The environment: ours, with env's variables replaced or added.
        std::vector<std::string> environment;
        for (char** entry = environ; *entry != nullptr; entry++)
        {
            const char* equals = strchr(*entry, '=');
            const std::string name = equals ? std::string(*entry, equals - *entry) : std::string(*entry);
            bool replaced = false;
            for (const auto& [key, value] : env)
                replaced |= key == name;
            if (!replaced)
                environment.emplace_back(*entry);
        }
        for (const auto& [key, value] : env)
            environment.push_back(key + "=" + value);

        std::vector<char*> args, envp;
        for (const auto& arg : argv)
            args.push_back(const_cast<char*>(arg.c_str()));
        args.push_back(nullptr);
        for (const auto& entry : environment)
            envp.push_back(const_cast<char*>(entry.c_str()));
        envp.push_back(nullptr);

        posix_spawn_file_actions_t actions;
        posix_spawn_file_actions_init(&actions);
        posix_spawn_file_actions_addopen(&actions, STDIN_FILENO, "/dev/null", O_RDONLY, 0);
        posix_spawn_file_actions_addopen(&actions, STDOUT_FILENO, log.c_str(), O_WRONLY | O_CREAT | O_APPEND, 0644);
        posix_spawn_file_actions_adddup2(&actions, STDOUT_FILENO, STDERR_FILENO);

        pid_t pid = 0;
        const int error = posix_spawnp(&pid, args[0], &actions, nullptr, args.data(), envp.data());
        posix_spawn_file_actions_destroy(&actions);
        if (error != 0)
            return -1;

        int status = 0;
        while (waitpid(pid, &status, 0) < 0)
        {
            if (errno != EINTR)
                return -1;
        }
        return WIFEXITED(status) ? WEXITSTATUS(status) : 128 + (WIFSIGNALED(status) ? WTERMSIG(status) : 0);
    }

    std::filesystem::path ExecutableDirectory()
    {
        std::error_code ec;
        const auto self = std::filesystem::read_symlink("/proc/self/exe", ec);
        return ec ? std::filesystem::current_path() : self.parent_path();
    }
}
