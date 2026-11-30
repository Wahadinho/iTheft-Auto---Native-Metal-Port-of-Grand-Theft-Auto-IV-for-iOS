#!/bin/bash
# Usage: test/device/deploy.sh [preset]   (default linux-arm64-dev)
# Copies build/<preset>/dist/reliberty to the device (the previous binary is kept as reliberty.prev).
set -euo pipefail
. "$(dirname "$0")/common.sh"
PRESET="${1:-linux-arm64-dev}"
BIN="$ROOT/build/$PRESET/dist/reliberty"
[ -f "$BIN" ] || { echo "No $BIN; build it with tools/build/build.sh $PRESET" >&2; exit 1; }
require_idle
scp -q "$BIN" "$DEV:$DIR/reliberty.new"
dev "cd '$DIR' && { [ -f reliberty ] && cp -f reliberty reliberty.prev; true; } && mv -f reliberty.new reliberty && md5sum reliberty"
install_helpers
