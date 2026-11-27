#!/usr/bin/env bash
# Applies our changes to the submodules, kept as patches in this directory.
#
#   tools/patches/apply.sh [repository]     (default: this repository)
#
# tools/build/container-build.sh runs this inside the build container; run it by hand before a
# native CMake build. It is a no-op when the patches are already applied.
#
# The superproject pins every patched submodule (gitlink); this always uses that commit, not
# whatever branch the checkout happens to be on. A clean checkout at another commit (e.g. after
# `git submodule update --remote`) is moved back to the pin. Local changes are only discarded
# when they are exactly a committed version of the patch (see has_old_patch_applied).
set -euo pipefail

SRC="${1:-$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)}"

# True when the local changes are exactly an older committed version of the patch: the shared
# checkout often still carries the patch as it was before a main update. The index is built in a
# temporary file, so extra local edits (even outside the patch's hunks) never match.
has_old_patch_applied() {
    local path="$1" name="$2" pinned="$3" rev index pinned_tree patched_tree index_tree
    pinned_tree=$(git -C "$SRC/$path" rev-parse "${pinned}^{tree}") || return 1
    index=$(mktemp)
    for rev in $(git -C "$SRC" rev-list HEAD -- "tools/patches/$name"); do
        GIT_INDEX_FILE="$index" git -C "$SRC/$path" read-tree "$pinned"
        if git -C "$SRC" show "${rev}:tools/patches/$name" \
                    | GIT_INDEX_FILE="$index" git -C "$SRC/$path" apply --cached - 2>/dev/null
        then
            patched_tree=$(GIT_INDEX_FILE="$index" git -C "$SRC/$path" write-tree) || continue
            index_tree=$(git -C "$SRC/$path" write-tree) || continue
            if { [ "$index_tree" = "$pinned_tree" ] || [ "$index_tree" = "$patched_tree" ]; } \
                    && GIT_INDEX_FILE="$index" git -C "$SRC/$path" diff --quiet; then
                rm -f "$index"
                return 0
            fi
        fi
    done
    rm -f "$index"
    return 1
}

patch_error() {
    echo "ERROR: tools/patches/$2 does not apply to $1 at the pinned ${3:0:12}." >&2
    echo "       Local changes or a stale patch; inspect 'git -C $1 status' and regenerate" >&2
    echo "       the patch from the pinned commit if needed." >&2
    exit 1
}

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
        has_old_patch_applied "$path" "$name" "$pinned" || patch_error "$path" "$name" "$pinned"
        echo "$path has an older tools/patches/$name applied; resetting to the pinned commit"
        git -C "$dir" reset --hard --quiet "$pinned"
        git -C "$dir" apply --check "$patch" 2>/dev/null || patch_error "$path" "$name" "$pinned"
    fi
    git -C "$dir" apply "$patch"
    echo "Applied $name"
}

apply_patch tools/XenonRecomp XenonRecomp.patch
apply_patch tools/XenosRecomp XenosRecomp.patch
apply_patch thirdparty/plume plume.patch
apply_patch thirdparty/imgui imgui.patch
