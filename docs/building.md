# Building

Everything builds inside podman containers (`tools/build/Containerfile`: Ubuntu 24.04, LLVM 18,
amd64 host tools plus arm64 target libraries; `Containerfile.x64` adds the amd64 libraries). The
host only needs podman; the images are built on first use (a few GB, ~15 minutes).

```
tools/build/build.sh [preset] [--shell]
```

| Preset | Build type | Debug tools | Output |
|---|---|---|---|
| `x64-dev` (default) | RelWithDebInfo | on | `build/x64-dev/dist/reliberty` |
| `x64-release` | Release + LTO | off | `build/x64-release/dist/reliberty` |
| `arm64-dev` | RelWithDebInfo | on | `build/arm64-dev/dist/reliberty` |
| `arm64-release` | Release + LTO | off | `build/arm64-release/dist/reliberty` |

`JOBS=<n>` sets the parallel jobs (default: all CPUs minus one, so the machine stays usable). `--shell` opens a shell in the container.
The arm64 binaries need glibc 2.39 (Fedora 40+, Ubuntu 24.04+).

`tools/patches/apply.sh` applies (or refreshes) the submodule patches and their pinned commits
on its own, for build paths that do not go through `tools/build/build.sh`.

## What happens

1. Our patches (`tools/patches/`) are applied to XenonRecomp, XenosRecomp, plume and imgui at
   the commits pinned by the submodules. A clean submodule checkout on another commit is
   restored to the pin first. A checkout carrying an older committed version of the patch is
   reset and patched again; any other local changes there stop the build.
2. Host tools are built (`tools/hosttools`): XenonRecomp, XenosRecomp, file_to_c and
   `xex_tool`, which reads the RPF archive key and the embedded shaders from `default.xex`.
3. From your game files, into `build/generated/` (never committed):
   - `rpf.key`: the archive key, found in `default.xex` by its SHA-1;
   - `ppc/`: the game's code recompiled to C++ (XenonRecomp, config `recomp/config/gta4.toml`);
   - `shaders/`: the shader containers from `common.rpf` (`tools/build/rpf_extract.py`) and
     `default.xex`;
   - `shader_cache.cpp`: those shaders recompiled to SPIR-V (XenosRecomp).
   Each step is skipped when its inputs have not changed.
4. CMake builds the engine (`src/`) and the recompiled code (`recomp/`) for the preset.

## Layout

```
src/        engine: kernel (XAM/XBOXKRNL), gpu (command processor, Xenos bridge), apu (XMA),
            hid, patches, debugging, user (config, paths)
recomp/     XenonRecomp config and the CMake for the generated code
tools/      build scripts, host tools, patches, XenonRecomp/XenosRecomp submodules
thirdparty/ submodules
test/       replays and test runners
gamefiles/  your game (gitignored)
build/      everything generated (gitignored)
```
