#include "process.h"

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <fstream>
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
#ifdef _WIN32
    namespace
    {
        // The builder's strings are UTF-8: its manifest sets the process code page to UTF-8
        // (tools/hosttools/windows-utf8.rc), so std::filesystem::path::string() gives UTF-8 too.
        std::wstring Wide(const std::string& text)
        {
            if (text.empty())
                return {};
            const int size = MultiByteToWideChar(CP_UTF8, 0, text.data(), int(text.size()), nullptr, 0);
            std::wstring wide(size, L'\0');
            MultiByteToWideChar(CP_UTF8, 0, text.data(), int(text.size()), wide.data(), size);
            return wide;
        }

        // One argument as CommandLineToArgvW (and the C runtime) reads it back.
        void AppendQuoted(std::wstring& line, const std::wstring& arg)
        {
            if (!line.empty())
                line += L' ';
            if (!arg.empty() && arg.find_first_of(L" \t\n\v\"") == std::wstring::npos)
            {
                line += arg;
                return;
            }
            line += L'"';
            size_t backslashes = 0;
            for (wchar_t c : arg)
            {
                if (c == L'\\')
                {
                    backslashes++;
                    continue;
                }
                // Backslashes are literal unless a quote follows them.
                line.append(c == L'"' ? backslashes * 2 + 1 : backslashes, L'\\');
                backslashes = 0;
                line += c;
            }
            line.append(backslashes * 2, L'\\');
            line += L'"';
        }

        // An argument in a response file, as clang reads it (GNU quoting: a backslash escapes
        // the next character).
        std::string ResponseFileQuoted(const std::string& arg)
        {
            std::string quoted = "\"";
            for (char c : arg)
            {
                if (c == '\\' || c == '"')
                    quoted += '\\';
                quoted += c;
            }
            return quoted + "\"";
        }
    }

    int RunProcess(const std::vector<std::string>& argv, const std::filesystem::path& log, const Environment& env)
    {
        std::wstring line;
        for (const auto& arg : argv)
            AppendQuoted(line, Wide(arg));
        // Windows limits a command line to 32767 characters; the link of every generated object
        // goes past that. The tools that get such long commands (clang) read response files.
        if (line.size() > 30000)
        {
            std::filesystem::path rsp = log;
            rsp.replace_extension(".rsp");
            std::ofstream out(rsp, std::ios::binary | std::ios::trunc);
            for (size_t i = 1; i < argv.size(); i++)
                out << ResponseFileQuoted(argv[i]) << "\n";
            out.close();
            line.clear();
            AppendQuoted(line, Wide(argv[0]));
            AppendQuoted(line, L"@" + rsp.wstring());
        }

        // The environment: ours, with env's variables replaced or added (names ignore case).
        std::vector<std::wstring> environment;
        if (wchar_t* block = GetEnvironmentStringsW())
        {
            for (const wchar_t* entry = block; *entry != L'\0'; entry += wcslen(entry) + 1)
            {
                const wchar_t* equals = wcschr(entry + 1, L'='); // "=C:=C:\..." entries start with '='
                const std::wstring name = equals ? std::wstring(entry, equals - entry) : std::wstring(entry);
                bool replaced = false;
                for (const auto& [key, value] : env)
                    replaced |= _wcsicmp(Wide(key).c_str(), name.c_str()) == 0;
                if (!replaced)
                    environment.emplace_back(entry);
            }
            FreeEnvironmentStringsW(block);
        }
        for (const auto& [key, value] : env)
            environment.push_back(Wide(key + "=" + value));
        std::wstring block;
        for (const auto& entry : environment)
            block += entry + L'\0';
        block += L'\0';

        SECURITY_ATTRIBUTES inherit{ sizeof(inherit), nullptr, TRUE };
        HANDLE output = CreateFileW(log.wstring().c_str(), FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
            &inherit, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        HANDLE input = CreateFileW(L"NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, &inherit, OPEN_EXISTING, 0, nullptr);
        if (output == INVALID_HANDLE_VALUE || input == INVALID_HANDLE_VALUE)
        {
            if (output != INVALID_HANDLE_VALUE)
                CloseHandle(output);
            if (input != INVALID_HANDLE_VALUE)
                CloseHandle(input);
            return -1;
        }

        // Only these two handles are inherited: the builder starts compiles in parallel, and a
        // child must not keep another one's log open.
        HANDLE handles[] = { input, output };
        SIZE_T size = 0;
        InitializeProcThreadAttributeList(nullptr, 1, 0, &size);
        std::vector<char> attributeStorage(size);
        auto* attributes = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(attributeStorage.data());
        InitializeProcThreadAttributeList(attributes, 1, 0, &size);
        UpdateProcThreadAttribute(attributes, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST, handles, sizeof(handles), nullptr, nullptr);

        STARTUPINFOEXW startup{};
        startup.StartupInfo.cb = sizeof(startup);
        startup.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
        startup.StartupInfo.hStdInput = input;
        startup.StartupInfo.hStdOutput = output;
        startup.StartupInfo.hStdError = output;
        startup.lpAttributeList = attributes;

        PROCESS_INFORMATION process{};
        const BOOL started = CreateProcessW(nullptr, line.data(), nullptr, nullptr, TRUE,
            CREATE_UNICODE_ENVIRONMENT | CREATE_NO_WINDOW | EXTENDED_STARTUPINFO_PRESENT, block.data(), nullptr,
            &startup.StartupInfo, &process);
        DeleteProcThreadAttributeList(attributes);
        CloseHandle(output);
        CloseHandle(input);
        if (!started)
            return -1;

        WaitForSingleObject(process.hProcess, INFINITE);
        DWORD code = 0;
        GetExitCodeProcess(process.hProcess, &code);
        CloseHandle(process.hThread);
        CloseHandle(process.hProcess);
        return int(code);
    }

    std::filesystem::path ExecutableDirectory()
    {
        std::wstring path(MAX_PATH, L'\0');
        for (;;)
        {
            const DWORD length = GetModuleFileNameW(nullptr, path.data(), DWORD(path.size()));
            if (length == 0)
                return std::filesystem::current_path();
            if (length < path.size())
            {
                path.resize(length);
                return std::filesystem::path(path).parent_path();
            }
            path.resize(path.size() * 2);
        }
    }
#else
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
#endif
}
