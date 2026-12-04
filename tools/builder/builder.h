#pragma once

// reliberty-builder (issue #72): builds the game on the player's machine from their own game
// files and an engine bundle (tools/build/make_bundle.py), which holds everything that is not
// derived from the game. The CLI (cli.cpp) and, later, the GUI drive Build().

#include <cstddef>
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
        unsigned jobs = 0;               // parallel compiles; 0: processors - 1
        bool keepWork = false;           // keep <output>/.reliberty-build (generated code, objects, logs)
        bool anyGameVersion = false;     // build from a default.xex the bundle does not list
    };

    struct Progress
    {
        std::string step;   // "Recompiling code", "Compiling", ...
        std::string detail; // the file being worked on, if any
        size_t done = 0;    // items of this step finished
        size_t total = 0;   // 0: the step has no countable items
    };

    using ProgressCallback = std::function<void(const Progress&)>;

    // Returns an empty string on success, else what went wrong (with the log to look at).
    std::string Build(const Options& options, const ProgressCallback& progress);
}
