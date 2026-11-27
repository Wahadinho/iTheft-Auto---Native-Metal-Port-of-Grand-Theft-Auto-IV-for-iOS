#!/usr/bin/env bash
# Runs inside the build container (started by tools/build/build.sh).
# The repository is mounted at /src, the player's game files (read-only) at /gamefiles.
#
#   container-build.sh <preset>   x64-dev | x64-release | arm64-dev | arm64-release
#
# Everything derived from the game goes to build/generated/ and is never committed:
#   rpf.key        RPF archive key, read from default.xex
#   ppc/           C++ recompiled from default.xex (XenonRecomp)
#   shaders/       shader containers from common.rpf and default.xex
#   shader_cache.cpp  those shaders recompiled to SPIR-V (XenosRecomp)
set -euo pipefail

PRESET="${1:?usage: container-build.sh <preset>}"
SRC=/src
BUILD="$SRC/build"
GEN="$BUILD/generated"
GAMEFILES=/gamefiles
HOST_BUILD="$BUILD/host-tools"
HOST_BIN="$BUILD/host-bin"
JOBS="${JOBS:-8}"
DXC_DIR="$SRC/tools/XenosRecomp/thirdparty/dxc-bin"

ARCH="${PRESET%%-*}"
VARIANT="${PRESET#*-}"
case "$VARIANT" in
    dev)     BUILD_TYPE=RelWithDebInfo; LTO=OFF; DEBUG_TOOLS=ON ;;
    release) BUILD_TYPE=Release;        LTO=ON;  DEBUG_TOOLS=OFF ;;
    *) echo "Unknown preset $PRESET" >&2; exit 1 ;;
esac
case "$ARCH" in
    x64)
        TARGET_ARCH_FLAGS="" # CMakeLists.txt adds -march=sandybridge
        TARGET_TRIPLET=x64-linux
        VCPKG_ARCH=x64
        TARGET_PKG_CONFIG=/usr/lib/x86_64-linux-gnu/pkgconfig:/usr/share/pkgconfig ;;
    arm64)
        TARGET_ARCH_FLAGS="-march=armv8.2-a+crc+fp16+dotprod"
        TARGET_TRIPLET=arm64-linux-clang
        VCPKG_ARCH=arm64
        TARGET_PKG_CONFIG="${PKG_CONFIG_LIBDIR:-}" ;;
    *) echo "Unknown preset $PRESET" >&2; exit 1 ;;
esac
TARGET_BUILD="$BUILD/$PRESET"

log() { printf '\n\033[1;36m==> %s\033[0m\n' "$*"; }
newer() { [ ! -e "$1" ] || [ -n "$(find "${@:2}" -newer "$1" -print -quit 2>/dev/null)" ]; }

git config --global --add safe.directory '*'

if [ ! -f "$GAMEFILES/default.xex" ] || [ ! -f "$GAMEFILES/common.rpf" ]; then
    echo "ERROR: default.xex and common.rpf are needed in the game files (see gamefiles/README.md)." >&2
    exit 1
fi

# ---------------------------------------------------------------------------
# Our changes to submodules, kept as patches (applied once).
#
# The superproject pins every patched submodule (gitlink); builds always use that commit, not
# whatever branch the checkout happens to be on. A clean checkout at another commit (e.g. after
# `git submodule update --remote`) is moved back to the pin; local changes are never discarded.
# ---------------------------------------------------------------------------
apply_patch() {
    local path="$1" name="$2"
    local dir="$SRC/$path" patch="$SRC/tools/patches/$name" pinned head
    pinned=$(git -C "$SRC" rev-parse "HEAD:$path") || {
        echo "ERROR: $path is not recorded in the repository" >&2
        exit 1
    }
    head=$(git -C "$dir" rev-parse HEAD) || {
        echo "ERROR: $path is not checked out (git submodule update --init $path)" >&2
        exit 1
    }

    if [ "$head" != "$pinned" ]; then
        if [ -n "$(git -C "$dir" status --porcelain --untracked-files=no)" ]; then
            echo "ERROR: $path is at ${head:0:12} with local changes, but the repository pins" \
                 "${pinned:0:12}." >&2
            echo "       Commit, stash or discard them, then run:" >&2
            echo "       git submodule update --init --checkout $path" >&2
            exit 1
        fi
        echo "$path is at ${head:0:12}; restoring the pinned ${pinned:0:12}"
        git -C "$dir" checkout --quiet --detach "$pinned"
    fi

    if git -C "$dir" apply --check --reverse "$patch" 2>/dev/null; then
        echo "tools/patches/$name already applied"
        return
    fi

    if ! git -C "$dir" apply --check "$patch" 2>/dev/null; then
        echo "ERROR: tools/patches/$name does not apply to $path at the pinned ${pinned:0:12}." >&2
        echo "       Local changes or a stale patch; inspect 'git -C $path status' and regenerate" >&2
        echo "       the patch from the pinned commit if needed." >&2
        exit 1
    fi
    git -C "$dir" apply "$patch"
    echo "Applied $name"
}
apply_patch tools/XenonRecomp XenonRecomp.patch
apply_patch tools/XenosRecomp XenosRecomp.patch
apply_patch thirdparty/plume plume.patch
apply_patch thirdparty/imgui imgui.patch

# ---------------------------------------------------------------------------
# Stage 1: native code-generation tools.
# ---------------------------------------------------------------------------
log "Stage 1: host tools (XenonRecomp, XenosRecomp, xex_tool, file_to_c)"
env -u PKG_CONFIG_LIBDIR cmake -S "$SRC/tools/hosttools" -B "$HOST_BUILD" -G Ninja \
    -DCMAKE_BUILD_TYPE=Release -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++ > /dev/null
env -u PKG_CONFIG_LIBDIR cmake --build "$HOST_BUILD" --target XenonRecomp XenosRecomp xex_tool file_to_c -j "$JOBS"
mkdir -p "$HOST_BIN" "$GEN"
cp "$HOST_BUILD/XenonRecomp/XenonRecomp/XenonRecomp" "$HOST_BUILD/XenosRecomp/XenosRecomp/XenosRecomp" \
    "$HOST_BUILD/xex_tool" "$HOST_BUILD/file_to_c/file_to_c" "$HOST_BIN/"

# ---------------------------------------------------------------------------
# Stage 1a: RPF key and C++ from default.xex.
# ---------------------------------------------------------------------------
if newer "$GEN/rpf.key" "$GAMEFILES/default.xex"; then
    "$HOST_BIN/xex_tool" aes-key "$GAMEFILES/default.xex" "$GEN/rpf.key"
fi

STAMP="$GEN/ppc.stamp"
CFG="$SRC/recomp/config"
if newer "$STAMP" "$GAMEFILES/default.xex" "$CFG" "$HOST_BIN/XenonRecomp" "$SRC/tools/XenonRecomp/XenonUtils/ppc_context.h"; then
    log "Stage 1a: recompiling default.xex to C++ (XenonRecomp)"
    rm -f "$STAMP"
    rm -rf "$GEN/ppc" && mkdir -p "$GEN/ppc"
    # The checked-in config, reading the game files and writing to build/. XenonRecomp appends
    # these paths to the config's directory as strings, so they must be relative to it.
    rel() { realpath --relative-to="$GEN" "$1"; }
    sed -e "s|^file_path = .*|file_path = \"$(rel "$GAMEFILES/default.xex")\"|" \
        -e "s|^out_directory_path = .*|out_directory_path = \"ppc\"|" \
        -e "s|^switch_table_file_path = .*|switch_table_file_path = \"$(rel "$CFG/gta4_switch_tables.toml")\"|" \
        "$CFG/gta4.toml" > "$GEN/recomp.toml"
    "$HOST_BIN/XenonRecomp" "$GEN/recomp.toml" "$SRC/tools/XenonRecomp/XenonUtils/ppc_context.h" \
        | { grep -v '^Recompiling functions' || true; }
    touch "$STAMP"
else
    log "Stage 1a: recompiled C++ is up to date"
fi
echo "$(ls "$GEN/ppc"/ppc_recomp.*.cpp | wc -l) ppc_recomp chunk(s)"

# ---------------------------------------------------------------------------
# Stage 1b: GTA IV shaders -> shader_cache.cpp (XenosRecomp, HLSL -> SPIR-V via dxc).
# ---------------------------------------------------------------------------
SHADERS="$GEN/shaders"
if newer "$SHADERS/.stamp" "$GAMEFILES/common.rpf" "$GAMEFILES/default.xex" "$GEN/rpf.key" "$SRC/tools/build/rpf_extract.py"; then
    rm -rf "$SHADERS"
    python3 -I "$SRC/tools/build/rpf_extract.py" --shaders "$GEN/rpf.key" "$GAMEFILES/common.rpf" "$SHADERS"
    "$HOST_BIN/xex_tool" shaders "$GAMEFILES/default.xex" "$SHADERS/xex"
    touch "$SHADERS/.stamp"
fi
SHADER_STAMP="$GEN/shader_cache.stamp"
if newer "$SHADER_STAMP" "$SHADERS/.stamp" "$HOST_BIN/XenosRecomp" "$SRC/tools/XenosRecomp/XenosRecomp/shader_common.h"; then
    log "Stage 1b: recompiling $(find "$SHADERS" -name '*.xsh' | wc -l) shaders (XenosRecomp)"
    rm -f "$SHADER_STAMP"
    LD_LIBRARY_PATH="$DXC_DIR/lib/x64" "$HOST_BIN/XenosRecomp" "$SHADERS" "$GEN/shader_cache.cpp.tmp" \
        "$SRC/tools/XenosRecomp/XenosRecomp/shader_common.h" | { grep -v '^Recompiling shaders\.\.\.' || true; }
    mv "$GEN/shader_cache.cpp.tmp" "$GEN/shader_cache.cpp"
    touch "$SHADER_STAMP"
else
    log "Stage 1b: shader cache is up to date"
fi

# ---------------------------------------------------------------------------
# Stage 2: the game.
# ---------------------------------------------------------------------------
log "Stage 2: configuring $PRESET ($BUILD_TYPE, LTO $LTO, debug tools $DEBUG_TOOLS)"
export PKG_CONFIG_LIBDIR="$TARGET_PKG_CONFIG"
export VCPKG_ROOT="$SRC/thirdparty/vcpkg"
export VCPKG_DOWNLOADS=/tmp/vcpkg-downloads
export VCPKG_DISABLE_METRICS=1
if [ ! -x "$VCPKG_ROOT/vcpkg" ]; then
    . "$VCPKG_ROOT/scripts/vcpkg-tool-metadata.txt"
    curl -fL --retry 3 -o /tmp/vcpkg-tool \
        "https://github.com/microsoft/vcpkg-tool/releases/download/$VCPKG_TOOL_RELEASE_TAG/vcpkg-glibc"
    echo "$VCPKG_GLIBC_SHA  /tmp/vcpkg-tool" | sha512sum -c -
    chmod +x /tmp/vcpkg-tool && mv /tmp/vcpkg-tool "$VCPKG_ROOT/vcpkg"
fi

cmake -S "$SRC" -B "$TARGET_BUILD" -G Ninja \
    -DCMAKE_BUILD_TYPE="$BUILD_TYPE" \
    -DCMAKE_INTERPROCEDURAL_OPTIMIZATION="$LTO" \
    -DCMAKE_TOOLCHAIN_FILE="$VCPKG_ROOT/scripts/buildsystems/vcpkg.cmake" \
    -DVCPKG_CHAINLOAD_TOOLCHAIN_FILE="$SRC/toolchains/linux-clang.cmake" \
    -DVCPKG_OVERLAY_TRIPLETS="$SRC/tools/build/triplets" \
    -DVCPKG_TARGET_TRIPLET="$TARGET_TRIPLET" \
    -DVCPKG_HOST_TRIPLET=x64-linux \
    -DVCPKG_TARGET_ARCHITECTURE="$VCPKG_ARCH" \
    -DCMAKE_C_FLAGS="$TARGET_ARCH_FLAGS" \
    -DCMAKE_CXX_FLAGS="$TARGET_ARCH_FLAGS" \
    -DRELIBERTY_GENERATED_DIR="$GEN" \
    -DRELIBERTY_DEBUG_TOOLS="$DEBUG_TOOLS" \
    -DRELIBERTY_HOST_TOOLS_DIR="$HOST_BIN" \
    "-DRELIBERTY_HOST_DXC_TOOL=LD_LIBRARY_PATH=$DXC_DIR/lib/x64;$DXC_DIR/bin/x64/dxc-linux"

log "Stage 2: building reliberty ($PRESET)"
cmake --build "$TARGET_BUILD" --target reliberty -j "$JOBS"

# ---------------------------------------------------------------------------
# Package: one binary (it contains code recompiled from your game: do not distribute it).
# ---------------------------------------------------------------------------
DIST="$TARGET_BUILD/dist"
rm -rf "$DIST" && mkdir -p "$DIST"
cp "$TARGET_BUILD/src/reliberty" "$DIST/"
llvm-strip --strip-debug "$DIST/reliberty"
log "Done: build/$PRESET/dist/reliberty"
file "$DIST/reliberty"
echo "Highest glibc symbol version required: $(llvm-readelf --version-info "$DIST/reliberty" 2>/dev/null | grep -o 'GLIBC_[0-9.]*' | sort -uV | tail -1)"
