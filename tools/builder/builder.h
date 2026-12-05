#pragma once

// reliberty-builder (issue #72): builds the game on the player's machine from their own game
// files and an engine bundle (tools/build/make_bundle.py), which holds everything that is not
// derived from the game. The CLI (cli.cpp) and the GUI (gui/) drive Build().

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <string>

namespace Builder
{
    enum class GameFilesMode
    {
        Link, // gamefiles/ in the output is a symbolic link to the game files
        Copy, // gamefiles/ is a copy
        None, // the game finds its files elsewhere (--gamefiles, $RELIBERTY_GAMEFILES, ...)
    };

    struct Options
    {
        std::filesystem::path bundle;    // the engine bundle (manifest.toml)
        std::filesystem::path gameFiles; // the game disc's contents (default.xex, common.rpf, ...)
        std::filesystem::path output;    // the folder to play from
        GameFilesMode gameFilesMode = GameFilesMode::Link;
        unsigned jobs = 0;               // parallel compiles; 0: DefaultJobs()
        bool keepWork = false;           // keep <output>/.reliberty-build (generated code, objects, logs)
        bool anyGameVersion = false;     // build from a default.xex the bundle does not list
        const std::atomic<bool>* cancel = nullptr; // set to stop the build (running tools are stopped)
    };

    // The steps of a build, in order. A step whose inputs have not changed since the last build
    // in the same output folder is skipped without a report.
    enum class Step
    {
        CheckGameFiles,
        ExtractShaders,
        RecompileCode,
        RecompileShaders,
        Compile,
        Link,
        PlaceGameFiles,
        CleanUp,
        Done,
    };

    struct Progress
    {
        Step id = Step::CheckGameFiles;
        std::string step;   // "Recompiling code", "Compiling", ...
        std::string detail; // the file being worked on, if any
        size_t done = 0;    // items of this step finished
        size_t total = 0;   // 0: the step has no countable items
    };

    using ProgressCallback = std::function<void(const Progress&)>;

    // What Build() returns when Options::cancel stopped it.
    inline constexpr const char* kCancelled = "The build was cancelled.";

    // Returns an empty string on success, else what went wrong (with the log to look at).
    std::string Build(const Options& options, const ProgressCallback& progress);

    // Whether `gameFiles` holds default.xex and common.rpf of a version the bundle supports: an
    // empty string, or what is wrong. Reads default.xex (a few MB).
    std::string CheckGameFiles(const std::filesystem::path& bundle, const std::filesystem::path& gameFiles);

    // Parallel compiles when Options::jobs is 0: processors - 1, and no more than the memory
    // allows (a compile of the generated code peaks at ~320 MB).
    unsigned DefaultJobs();

    // Disk space a build needs in the output folder besides copied game files: the work folder at
    // its largest (generated code and objects) and the executable.
    inline constexpr uint64_t kBuildSpace = 3ull << 30;
}
