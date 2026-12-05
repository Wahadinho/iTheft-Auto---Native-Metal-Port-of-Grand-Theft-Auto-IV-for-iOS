#include "builder.h"
#include "process.h"

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <fstream>
#include <map>
#include <mutex>
#include <sstream>
#include <thread>
#include <vector>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#endif

#include <TinySHA1.hpp>
#include <toml++/toml.hpp>

namespace fs = std::filesystem;

namespace Builder
{
    namespace
    {
        // The bundle's manifest.toml (tools/build/make_bundle.py). Paths are relative to the bundle.
        struct Manifest
        {
            std::vector<std::string> supportedXex; // SHA-1 of the default.xex versions the bundle was made for
            std::vector<std::string> compile;      // command template: {bundle} {gen} {source} {object}
            std::vector<std::string> link;         // command template: {bundle} {objects} {output}
            std::string output;                    // the executable's name
            std::map<std::string, std::string> files; // xenon_recomp, xenos_recomp, xex_tool, tool_libraries,
                                                       // recomp_config, switch_tables, context_template,
                                                       // shader_common, ppc_config
        };

        struct BuildError
        {
            std::string message;
        };

        [[noreturn]] void Fail(std::string message)
        {
            throw BuildError{ std::move(message) };
        }

        std::vector<std::string> StringArray(const toml::node_view<const toml::node>& node, const char* name)
        {
            const toml::array* array = node.as_array();
            if (array == nullptr)
                Fail(std::string("manifest.toml: ") + name + " is missing");
            std::vector<std::string> result;
            for (const auto& item : *array)
                result.push_back(item.value_or(std::string()));
            return result;
        }

        Manifest LoadManifest(const fs::path& bundle)
        {
            const fs::path path = bundle / "manifest.toml";
            if (!fs::exists(path))
                Fail("No engine bundle in " + bundle.string() + " (manifest.toml is missing).");
            toml::table table;
            try
            {
                table = toml::parse_file(path.string());
            }
            catch (const toml::parse_error& error)
            {
                Fail("manifest.toml: " + std::string(error.description()));
            }

            Manifest manifest;
            const toml::table& constTable = table;
            manifest.supportedXex = StringArray(constTable["game"]["xex_sha1"], "game.xex_sha1");
            manifest.compile = StringArray(constTable["compile"]["command"], "compile.command");
            manifest.link = StringArray(constTable["link"]["command"], "link.command");
            manifest.output = constTable["link"]["output"].value_or(std::string("reliberty"));
            if (const toml::table* files = constTable["files"].as_table())
            {
                for (const auto& [key, value] : *files)
                    manifest.files[std::string(key.str())] = value.value_or(std::string());
            }
            for (const char* key : { "xenon_recomp", "xenos_recomp", "xex_tool", "tool_libraries", "recomp_config",
                     "switch_tables", "context_template", "shader_common", "ppc_config" })
            {
                if (manifest.files[key].empty())
                    Fail(std::string("manifest.toml: files.") + key + " is missing");
            }
            return manifest;
        }

        std::string Sha1Hex(const fs::path& path)
        {
            std::ifstream in(path, std::ios::binary);
            sha1::SHA1 sha;
            std::vector<char> buffer(1 << 20);
            while (in)
            {
                in.read(buffer.data(), std::streamsize(buffer.size()));
                if (in.gcount() > 0)
                    sha.processBytes(buffer.data(), size_t(in.gcount()));
            }
            sha1::SHA1::digest32_t digest;
            sha.finalize(digest);
            char hex[41];
            for (int i = 0; i < 5; i++)
                snprintf(hex + i * 8, 9, "%08x", digest[i]);
            return hex;
        }

        std::string ReadFile(const fs::path& path)
        {
            std::ifstream in(path, std::ios::binary);
            std::ostringstream content;
            content << in.rdbuf();
            return content.str();
        }

        // The last lines of a log, for an error message.
        std::string Tail(const fs::path& log, size_t lines = 20)
        {
            std::vector<std::string> all;
            std::ifstream in(log);
            for (std::string line; std::getline(in, line);)
                all.push_back(line);
            std::string tail;
            for (size_t i = all.size() > lines ? all.size() - lines : 0; i < all.size(); i++)
                tail += "  " + all[i] + "\n";
            return tail;
        }

        // Replaces the {name} placeholders in a command template; {objects} expands to one
        // argument per object file.
        std::vector<std::string> Expand(const std::vector<std::string>& command, const std::map<std::string, std::string>& values,
            const std::vector<std::string>& objects = {})
        {
            std::vector<std::string> result;
            for (const auto& arg : command)
            {
                if (arg == "{objects}")
                {
                    result.insert(result.end(), objects.begin(), objects.end());
                    continue;
                }
                std::string expanded = arg;
                for (const auto& [name, value] : values)
                {
                    const std::string key = "{" + name + "}";
                    for (size_t at = expanded.find(key); at != std::string::npos; at = expanded.find(key, at + value.size()))
                        expanded.replace(at, key.size(), value);
                }
                result.push_back(std::move(expanded));
            }
            return result;
        }

        // Whether `output` is missing or older than any of `inputs` (a step's inputs changed).
        bool Stale(const fs::path& output, std::initializer_list<fs::path> inputs)
        {
            std::error_code ec;
            const auto outputTime = fs::last_write_time(output, ec);
            if (ec)
                return true;
            for (const auto& input : inputs)
            {
                if (fs::last_write_time(input, ec) > outputTime || ec)
                    return true;
            }
            return false;
        }

        void Touch(const fs::path& path)
        {
            std::ofstream(path, std::ios::trunc).close();
        }

        // A symbolic link or (Windows) a directory junction, which std::filesystem may not report
        // as a link.
        bool IsLink(const fs::path& path)
        {
#ifdef _WIN32
            const DWORD attributes = GetFileAttributesW(path.wstring().c_str());
            return attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0;
#else
            std::error_code ec;
            return fs::is_symlink(fs::symlink_status(path, ec));
#endif
        }

        // Removes the link itself, never what it points to.
        void RemoveLink(const fs::path& path)
        {
#ifdef _WIN32
            if (!RemoveDirectoryW(path.wstring().c_str()) && !DeleteFileW(path.wstring().c_str()))
                Fail("Could not remove the link " + path.string() + " (error " + std::to_string(GetLastError()) + ").");
#else
            fs::remove(path);
#endif
        }

        // The checks of CheckGameFiles(); Fail()s with what is wrong.
        void CheckGame(const Manifest& manifest, const fs::path& gameFiles, bool anyVersion)
        {
            const fs::path xex = gameFiles / "default.xex";
            if (!fs::exists(xex) || !fs::exists(gameFiles / "common.rpf"))
                Fail("default.xex and common.rpf are not in " + gameFiles.string() +
                    ". Choose the folder with the contents of the game disc (see gamefiles/README.md).");
            const std::string sha1 = Sha1Hex(xex);
            const auto& supported = manifest.supportedXex;
            if (std::find(supported.begin(), supported.end(), sha1) == supported.end() && !anyVersion)
                Fail("This default.xex (SHA-1 " + sha1 + ") is not a version this build supports. reliberty needs "
                    "Grand Theft Auto IV for Xbox 360 as on the disc, without title updates.");
        }

        class Run
        {
        public:
            Run(const Options& options, const ProgressCallback& progress)
                : m_options(options), m_progress(progress)
            {
            }

            void Execute()
            {
                m_bundle = fs::absolute(m_options.bundle);
                m_gameFiles = fs::absolute(m_options.gameFiles);
                m_output = fs::absolute(m_options.output);
                m_work = m_output / ".reliberty-build";
                m_manifest = LoadManifest(m_bundle);
                m_manifestPath = m_bundle / "manifest.toml";

                Report(Step::CheckGameFiles, "Checking game files");
                m_xex = m_gameFiles / "default.xex";
                m_rpf = m_gameFiles / "common.rpf";
                CheckGame(m_manifest, m_gameFiles, m_options.anyGameVersion);
                fs::create_directories(m_work / "logs");
                ExtractShaders();
                RecompileCode();
                RecompileShaders();
                Compile();
                Link();
                PlaceGameFiles();
                if (!m_options.keepWork)
                {
                    Report(Step::CleanUp, "Cleaning up");
                    fs::remove_all(m_work);
                }
                Report(Step::Done, "Done");
            }

        private:
            void Report(Step id, const std::string& step, const std::string& detail = {}, size_t done = 0, size_t total = 0)
            {
                CheckCancel();
                if (m_progress)
                    m_progress(Progress{ id, step, detail, done, total });
            }

            bool Cancelled() const
            {
                return m_options.cancel != nullptr && m_options.cancel->load();
            }

            void CheckCancel() const
            {
                if (Cancelled())
                    Fail(kCancelled);
            }

            fs::path BundleFile(const std::string& key) const
            {
                return m_bundle / m_manifest.files.at(key);
            }

            Environment ToolEnvironment() const
            {
#ifdef _WIN32
                // dxcompiler.dll and dxil.dll are next to XenosRecomp.exe, where Windows looks first.
                return {};
#else
                // XenosRecomp loads dxcompiler from the bundle.
                std::string libraries = BundleFile("tool_libraries").string();
                if (const char* existing = getenv("LD_LIBRARY_PATH"); existing != nullptr && *existing != '\0')
                    libraries += ":" + std::string(existing);
                return { { "LD_LIBRARY_PATH", libraries } };
#endif
            }

            // `file` relative to `directory`, for XenonRecomp's config (it appends the paths to the
            // config's directory). A file on another drive has no relative path: it is copied in.
            std::string RelativeTo(const fs::path& file, const fs::path& directory)
            {
                fs::path relative = fs::relative(file, directory);
                if (relative.empty())
                {
                    fs::copy_file(file, directory / file.filename(), fs::copy_options::update_existing);
                    relative = file.filename();
                }
                return relative.generic_string();
            }

            void RunTool(const std::string& name, const std::vector<std::string>& argv)
            {
                const fs::path log = m_work / "logs" / (name + ".log");
                fs::remove(log);
                const int code = RunProcess(argv, log, ToolEnvironment(), m_options.cancel);
                CheckCancel();
                if (code != 0)
                    Fail(name + " failed (exit code " + std::to_string(code) + "). The end of " + log.string() + ":\n" + Tail(log));
            }

            void ExtractShaders()
            {
                const fs::path shaders = m_work / "shaders";
                const fs::path stamp = m_work / "shaders.stamp";
                if (!Stale(stamp, { m_xex, m_rpf, m_manifestPath }))
                    return;
                Report(Step::ExtractShaders, "Extracting shaders");
                fs::remove_all(shaders);
                const std::string xexTool = BundleFile("xex_tool").string();
                RunTool("xex_tool-rpf", { xexTool, "rpf-shaders", m_xex.string(), m_rpf.string(), shaders.string() });
                RunTool("xex_tool-xex", { xexTool, "shaders", m_xex.string(), (shaders / "xex").string() });
                Touch(stamp);
            }

            void RecompileCode()
            {
                const fs::path gen = m_work / "gen";
                const fs::path stamp = m_work / "ppc.stamp";
                if (Stale(stamp, { m_xex, m_manifestPath }))
                {
                    Report(Step::RecompileCode, "Recompiling code");
                    fs::remove_all(gen / "ppc");
                    fs::create_directories(gen / "ppc");

                    // XenonRecomp appends the config's paths to its directory as strings, so they
                    // are written relative to it.
                    std::istringstream config(ReadFile(BundleFile("recomp_config")));
                    std::string rewritten;
                    for (std::string line; std::getline(config, line);)
                    {
                        auto starts = [&](const char* key) { return line.rfind(key, 0) == 0; };
                        if (starts("file_path ="))
                            line = "file_path = \"" + RelativeTo(m_xex, gen) + "\"";
                        else if (starts("out_directory_path ="))
                            line = "out_directory_path = \"ppc\"";
                        else if (starts("switch_table_file_path ="))
                            line = "switch_table_file_path = \"" + RelativeTo(BundleFile("switch_tables"), gen) + "\"";
                        rewritten += line + "\n";
                    }
                    std::ofstream(gen / "recomp.toml", std::ios::trunc) << rewritten;

                    RunTool("XenonRecomp", { BundleFile("xenon_recomp").string(), (gen / "recomp.toml").string(),
                        BundleFile("context_template").string() });
                    Touch(stamp);
                }

                // The engine in the bundle was compiled against this configuration.
                if (ReadFile(gen / "ppc" / "ppc_config.h") != ReadFile(BundleFile("ppc_config")))
                    Fail("The recompiled code does not match the engine bundle (ppc/ppc_config.h differs from the "
                        "bundle's). This default.xex is not the version the bundle was made for.");
            }

            void RecompileShaders()
            {
                const fs::path output = m_work / "gen" / "shader_cache.cpp";
                if (!Stale(output, { m_work / "shaders.stamp", m_manifestPath }))
                    return;
                Report(Step::RecompileShaders, "Recompiling shaders");
                const fs::path temporary = output.string() + ".tmp";
                RunTool("XenosRecomp", { BundleFile("xenos_recomp").string(), (m_work / "shaders").string(), temporary.string(),
                    BundleFile("shader_common").string() });
                fs::rename(temporary, output);
            }

            void Compile()
            {
                const fs::path gen = m_work / "gen";
                const fs::path objects = m_work / "obj";
                fs::create_directories(objects);

                std::vector<fs::path> sources;
                for (const auto& entry : fs::directory_iterator(gen / "ppc"))
                {
                    if (entry.path().extension() == ".cpp")
                        sources.push_back(entry.path());
                }
                sources.push_back(gen / "shader_cache.cpp");
                // Largest first, so the long compiles do not end up last on one core.
                std::sort(sources.begin(), sources.end(), [](const fs::path& a, const fs::path& b) {
                    return fs::file_size(a) > fs::file_size(b);
                });

                m_objects.clear();
                for (const auto& source : sources)
                    m_objects.push_back((objects / source.filename()).replace_extension(".o").string());

                const size_t total = sources.size();
                std::atomic<size_t> next = 0, done = 0;
                std::mutex mutex;
                std::string error;
                auto worker = [&]()
                {
                    for (size_t index = next++; index < total; index = next++)
                    {
                        {
                            std::lock_guard lock(mutex);
                            if (!error.empty() || Cancelled())
                                return;
                        }
                        const fs::path& source = sources[index];
                        const fs::path object = m_objects[index];
                        if (Stale(object, { source, m_manifestPath }))
                        {
                            const fs::path log = m_work / "logs" / (source.filename().string() + ".log");
                            fs::remove(log);
                            const fs::path partial = object.string() + ".tmp";
                            const auto argv = Expand(m_manifest.compile, { { "bundle", m_bundle.string() }, { "gen", gen.string() },
                                { "source", source.string() }, { "object", partial.string() } });
                            const int code = RunProcess(argv, log, {}, m_options.cancel);
                            std::lock_guard lock(mutex);
                            if (Cancelled())
                                return;
                            if (code != 0)
                            {
                                if (error.empty())
                                    error = "Compiling " + source.filename().string() + " failed (exit code " + std::to_string(code) +
                                        "). The end of " + log.string() + ":\n" + Tail(log);
                                return;
                            }
                            fs::rename(partial, object);
                        }
                        std::lock_guard lock(mutex);
                        if (m_progress)
                            m_progress(Progress{ Step::Compile, "Compiling", source.filename().string(), ++done, total });
                    }
                };

                const unsigned jobs = m_options.jobs != 0 ? m_options.jobs : DefaultJobs();
                Report(Step::Compile, "Compiling", {}, 0, total);
                std::vector<std::thread> threads;
                for (unsigned i = 0; i < std::min<size_t>(jobs, total); i++)
                    threads.emplace_back(worker);
                for (auto& thread : threads)
                    thread.join();
                CheckCancel();
                if (!error.empty())
                    Fail(error);
            }

            void Link()
            {
                Report(Step::Link, "Linking");
                const fs::path linked = m_work / m_manifest.output;
                fs::remove(linked);
                const auto argv = Expand(m_manifest.link, { { "bundle", m_bundle.string() }, { "output", linked.string() } }, m_objects);
                RunTool("link", argv);
                fs::create_directories(m_output);
                fs::rename(linked, m_output / m_manifest.output);
            }

            void PlaceGameFiles()
            {
                const fs::path target = m_output / "gamefiles";
                if (m_options.gameFilesMode == GameFilesMode::None)
                    return;
                // What a previous build left there is kept when it is what was asked for, and
                // replaced when it is not: a link by a copy, a copy by a link, a link to other files.
                std::error_code ec;
                const bool link = IsLink(target);
                const bool same = fs::equivalent(target, m_gameFiles, ec);
                if (same && !link)
                    return; // the game files are <output>/gamefiles themselves
                if (link)
                {
                    if (same && m_options.gameFilesMode == GameFilesMode::Link)
                        return;
                    RemoveLink(target);
                }
                else if (fs::exists(target))
                {
                    if (m_options.gameFilesMode == GameFilesMode::Copy)
                        return; // a copy (gamefiles.partial is renamed only when complete)
                    // Not a link and not the game files: a copy of them, made by an earlier build.
                    Report(Step::PlaceGameFiles, "Removing the copied game files");
                    fs::remove_all(target);
                }

                if (m_options.gameFilesMode == GameFilesMode::Link)
                {
                    Report(Step::PlaceGameFiles, "Linking game files");
                    std::error_code linkError;
                    fs::create_directory_symlink(m_gameFiles, target, linkError);
#ifdef _WIN32
                    // A symbolic link needs developer mode or administrator rights; a directory
                    // junction needs neither (local drives only).
                    if (linkError)
                    {
                        const fs::path log = m_work / "logs" / "junction.log";
                        fs::remove(log);
                        if (RunProcess({ "cmd.exe", "/d", "/c", "mklink", "/J", target.string(), m_gameFiles.string() }, log) == 0)
                            linkError.clear();
                    }
#endif
                    if (linkError)
                        Fail("Could not link " + target.string() + " to the game files (" + linkError.message() +
                            "). Copy them instead (--copy-game-files).");
                    return;
                }

                // Progress in MiB: the archives are a few large files.
                std::vector<fs::path> files;
                uint64_t total = 0;
                for (const auto& entry : fs::recursive_directory_iterator(m_gameFiles))
                {
                    if (entry.is_regular_file())
                    {
                        files.push_back(entry.path());
                        total += entry.file_size();
                    }
                }
                const fs::path partial = m_output / "gamefiles.partial";
                fs::remove_all(partial);
                std::vector<char> buffer(8 << 20);
                uint64_t copied = 0;
                for (const auto& file : files)
                {
                    const fs::path relative = fs::relative(file, m_gameFiles);
                    fs::create_directories((partial / relative).parent_path());
                    std::ifstream in(file, std::ios::binary);
                    std::ofstream out(partial / relative, std::ios::binary | std::ios::trunc);
                    while (in)
                    {
                        Report(Step::PlaceGameFiles, "Copying game files", relative.generic_string(), copied >> 20, total >> 20);
                        in.read(buffer.data(), std::streamsize(buffer.size()));
                        out.write(buffer.data(), in.gcount());
                        copied += uint64_t(in.gcount());
                    }
                    if (!out)
                        Fail("Could not copy " + file.string() + " to " + (partial / relative).string() + " (disk full?).");
                }
                fs::rename(partial, target);
                Report(Step::PlaceGameFiles, "Copying game files", {}, total >> 20, total >> 20);
            }

            const Options& m_options;
            const ProgressCallback& m_progress;
            Manifest m_manifest;
            fs::path m_manifestPath, m_bundle, m_gameFiles, m_output, m_work, m_xex, m_rpf;
            std::vector<std::string> m_objects;
        };
    }

    std::string CheckGameFiles(const fs::path& bundle, const fs::path& gameFiles)
    {
        try
        {
            CheckGame(LoadManifest(bundle), gameFiles, false);
            return {};
        }
        catch (const BuildError& error)
        {
            return error.message;
        }
        catch (const fs::filesystem_error& error)
        {
            return error.what();
        }
    }

    unsigned DefaultJobs()
    {
        // ~320 MB at most per compile, with room for the rest of the system.
        constexpr uint64_t perJob = 512ull << 20, reserve = 1ull << 30;
        const uint64_t memory = PhysicalMemory();
        const unsigned byMemory = memory > reserve + perJob ? unsigned((memory - reserve) / perJob) : 1;
        const unsigned processors = std::thread::hardware_concurrency();
        return std::max(1u, std::min(processors > 1 ? processors - 1 : 1, byMemory));
    }

    std::string Build(const Options& options, const ProgressCallback& progress)
    {
        try
        {
            Run(options, progress).Execute();
            return {};
        }
        catch (const BuildError& error)
        {
            return error.message;
        }
        catch (const fs::filesystem_error& error)
        {
            return error.what();
        }
    }
}
