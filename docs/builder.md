# reliberty-builder

Releases cannot contain the game: the binary includes code recompiled from the player's
`default.xex`. A release is instead an **engine bundle** with `reliberty-builder`, which builds the
game on the player's machine from their own game files (issue #72). This page describes the
pieces; the plan and its phases are in issue #72.

## Engine bundle

```
tools/build/build.sh linux-x64-prod --bundle
```

builds without game files into `build/linux-x64-prod-bundle/bundle/`:

```
reliberty-builder        the builder (CLI for now)
manifest.toml            compile and link command templates, supported default.xex SHA-1s, file paths
lib/                     libreliberty_engine.a and every archive the game links
include/                 what the generated code includes: ppc/ppc_config.h, simde, shader_cache.h
recomp/                  gta4.toml, gta4_switch_tables.toml, XenonRecomp's ppc_context.h template,
                         XenosRecomp's shader_common.h
tools/                   XenonRecomp, XenosRecomp, xex_tool; lib/ dxcompiler for XenosRecomp
```

How it is made (`container-build.sh --bundle`, `tools/build/make_bundle.py`):

- CMake with `RELIBERTY_ENGINE_BUNDLE=ON`: `reliberty_recomp` is a placeholder
  (`recomp/bundle_probe.cpp`) compiled with the flags the generated code gets, and the
  `reliberty` executable is configured but never built.
- `make_bundle.py` takes the placeholder's compile command (`compile_commands.json`) and the
  executable's link command (`ninja -t commands`) and replaces build-tree paths with
  placeholders (`{bundle}`, `{gen}`, `{source}`, `{object}`, `{objects}`, `{output}`). Archives
  are copied into `lib/`; system libraries found by path become `-l<name>`. A path it does not
  know stops it, so a build change that the bundle would miss is noticed there.
- The generated code is compiled without LTO; the engine keeps its (Thin)LTO, which the final
  link applies.
- The engine is compiled against `recomp/config/ppc_config.h` (see building.md); the builder
  refuses generated code whose `ppc_config.h` differs.

## Building the game

```
reliberty-builder --game-files <disc contents> --output <folder>
```

Steps (`tools/builder/builder.cpp`; each tool's output goes to `.reliberty-build/logs/`):

1. Check `default.xex` and `common.rpf`, and the SHA-1 of `default.xex` against
   `recomp/config/supported-xex.txt` (`--any-game-version` skips this).
2. Shaders: `xex_tool rpf-shaders` and `xex_tool shaders`.
3. Code: XenonRecomp with the bundle's `gta4.toml` (paths rewritten), then the ABI check.
4. Shaders: XenosRecomp to `shader_cache.cpp`.
5. Compile the generated files in parallel (`--jobs`, default processors - 1), largest first.
6. Link with the bundle's archives into `<output>/reliberty`.
7. `<output>/gamefiles`: a link to the game files (default), a copy (`--copy-game-files`), or
   nothing (`--no-game-files`).

Steps whose inputs have not changed are skipped when `--keep-work` kept `.reliberty-build`.

## Not yet (issue #72)

- A bundled toolchain: the builder runs `clang++` (with lld) from `PATH`, and links against the
  system's X11/glib development libraries. Phase 3 ships clang, lld and a sysroot.
- The host tools in the bundle are linked against the build image's glibc and libstdc++.
- Windows: the builder's process code is POSIX only; a Windows bundle needs Windows builds of the
  host tools and the builder.
- The GUI.
