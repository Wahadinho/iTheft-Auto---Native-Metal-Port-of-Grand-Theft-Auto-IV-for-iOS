#!/usr/bin/env bash
# Builds reliberty inside a podman container. Nothing is installed on the host.
#
# Usage: tools/build/build.sh [preset] [--shell]
#   preset   x64-dev (default) | x64-release | arm64-dev | arm64-release
#            dev:     RelWithDebInfo, debug tools compiled in (tracing, captures, live toggles)
#            release: Release + LTO, debug tools compiled out
#   --shell  open a shell in the build container instead of building
#
# The build reads default.xex and common.rpf from your game copy (see gamefiles/README.md),
# searched in this order:
#   $RELIBERTY_GAMEFILES
#   <repository>/gamefiles
#   ${XDG_DATA_HOME:-~/.local/share}/reliberty/gamefiles
#
# Environment: JOBS (parallel jobs, default: number of CPUs).
#              RELIBERTY_THIRDPARTY (shared thirdparty directory for a scratch clone; it is
#              mounted at /src/thirdparty inside the container).
# Output: build/<preset>/dist/reliberty (plus everything generated from the game in build/generated).
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
PRESET=x64-dev
SHELL_MODE=0
for arg in "$@"; do
    case "$arg" in
        --shell) SHELL_MODE=1 ;;
        x64-dev|x64-release|arm64-dev|arm64-release) PRESET="$arg" ;;
        -h|--help) sed -n '2,18p' "$0" | sed 's/^# \{0,1\}//'; exit 0 ;;
        *) echo "Unknown argument: $arg (try --help)" >&2; exit 1 ;;
    esac
done

find_gamefiles() {
    local candidate
    for candidate in "${RELIBERTY_GAMEFILES:-}" "$ROOT/gamefiles" "${XDG_DATA_HOME:-$HOME/.local/share}/reliberty/gamefiles"; do
        if [ -n "$candidate" ] && [ -f "$candidate/default.xex" ]; then
            realpath "$candidate"
            return 0
        fi
    done
    return 1
}

GAMEFILES="$(find_gamefiles)" || {
    echo "Game files not found: no default.xex in \$RELIBERTY_GAMEFILES, $ROOT/gamefiles or" >&2
    echo "${XDG_DATA_HOME:-$HOME/.local/share}/reliberty/gamefiles. See gamefiles/README.md." >&2
    [ "$SHELL_MODE" = 1 ] || exit 1
    GAMEFILES=""
}

# A scratch clone can use another checkout's thirdparty (submodules, vcpkg) without copying it.
# It cannot be a symlink inside the clone: the container only mounts $ROOT and its symlink
# target would not exist at /src/thirdparty. Mount the shared directory over it instead.
THIRDPARTY_MOUNTS=()
if [ -n "${RELIBERTY_THIRDPARTY:-}" ]; then
    THIRDPARTY="$(realpath "$RELIBERTY_THIRDPARTY")" || {
        echo "RELIBERTY_THIRDPARTY is not a directory: $RELIBERTY_THIRDPARTY" >&2
        exit 1
    }
    THIRDPARTY_MOUNTS=(-v "$THIRDPARTY:/src/thirdparty:z")
fi

CROSS_IMAGE=localhost/reliberty-cross:latest
X64_IMAGE=localhost/reliberty-x64:latest
podman image exists "$CROSS_IMAGE" || podman build -t "$CROSS_IMAGE" -f "$ROOT/tools/build/Containerfile" "$ROOT/tools/build"
IMAGE="$CROSS_IMAGE"
if [ "${PRESET%%-*}" = x64 ]; then
    podman image exists "$X64_IMAGE" || podman build -t "$X64_IMAGE" -f "$ROOT/tools/build/Containerfile.x64" "$ROOT/tools/build"
    IMAGE="$X64_IMAGE"
fi

# The host's AppArmor "curl" profile (if any) only lets curl write to places like /tmp, so the
# vcpkg download cache is mounted at /tmp/vcpkg-downloads inside the container.
mkdir -p "$ROOT/build/.home" "$ROOT/build/.vcpkg-downloads"
TTY=(); [ -t 0 ] && TTY=(-it)
MOUNTS=(-v "$ROOT:/src:z" -v "$ROOT/build/.vcpkg-downloads:/tmp/vcpkg-downloads:z")
[ -n "$GAMEFILES" ] && MOUNTS+=(-v "$GAMEFILES:/gamefiles:ro,z")
MOUNTS+=("${THIRDPARTY_MOUNTS[@]}")
CMD=(/src/tools/build/container-build.sh "$PRESET")
[ "$SHELL_MODE" = 1 ] && CMD=(bash)
ENVS=()
[ "${#THIRDPARTY_MOUNTS[@]}" -gt 0 ] && ENVS+=(-e RELIBERTY_SHARED_THIRDPARTY=1)

echo "reliberty: preset $PRESET, game files from ${GAMEFILES:-<none>}"
podman run --rm "${TTY[@]}" \
    --userns=keep-id \
    -e HOME=/src/build/.home \
    -e JOBS="${JOBS:-$(( $(nproc) > 1 ? $(nproc) - 1 : 1 ))}" \
    "${ENVS[@]}" \
    "${MOUNTS[@]}" \
    -w /src \
    "$IMAGE" "${CMD[@]}"

# The game finds its files in gamefiles/ next to the binary: link the copy the build used, so
# build/<preset>/dist/reliberty runs as it is (settings and saves stay in ~/.config and ~/.local/share).
if [ "$SHELL_MODE" = 0 ] && [ -n "$GAMEFILES" ] && [ -d "$ROOT/build/$PRESET/dist" ]; then
    ln -sfn "$GAMEFILES" "$ROOT/build/$PRESET/dist/gamefiles"
fi
