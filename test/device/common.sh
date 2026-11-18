# Sourced by the test/device scripts. Settings come from test/device/device.conf (gitignored):
#   RELIBERTY_DEVICE=user@host            ssh target (key-based login)
#   RELIBERTY_DEVICE_DIR=/path/on/device  working folder on the device (not /tmp: often RAM-backed):
#                                         reliberty binary, gamefiles/ (or a link to it), and
#                                         bin/ (helpers), logs/, live/ (debug triggers/outputs), replays/
#   RELIBERTY_DEVICE_ENV=/path            optional: NUL-separated environment of a graphical session
#                                         (gamescope etc.) to start the game in
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
[ -f "$ROOT/test/device/device.conf" ] && . "$ROOT/test/device/device.conf"
: "${RELIBERTY_DEVICE:?set RELIBERTY_DEVICE in test/device/device.conf}"
: "${RELIBERTY_DEVICE_DIR:?set RELIBERTY_DEVICE_DIR in test/device/device.conf}"
DEV="$RELIBERTY_DEVICE"
DIR="$RELIBERTY_DEVICE_DIR"
LIVE="$DIR/live"

dev() { ssh "$DEV" "$@"; }

# Never kill or replace a game the player is running unless FORCE=1.
require_idle() {
    if dev 'pgrep -x reliberty >/dev/null || pgrep -x LibertyRecomp >/dev/null'; then
        [ "${FORCE:-0}" = 1 ] || { echo "The game is running on $DEV; not touching it (FORCE=1 overrides)." >&2; exit 1; }
    fi
}

# Copies the on-device helpers (screenshot, GPU fault counter) to <device dir>/bin.
install_helpers() {
    dev "mkdir -p '$DIR/bin' '$DIR/logs' '$LIVE' '$DIR/replays'"
    scp -q "$ROOT/test/device/remote/"*.sh "$DEV:$DIR/bin/" && dev "chmod +x '$DIR'/bin/*.sh"
}
