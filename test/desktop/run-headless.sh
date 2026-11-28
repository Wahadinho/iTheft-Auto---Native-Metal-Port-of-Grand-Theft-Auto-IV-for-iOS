#!/bin/bash
# Runs a reliberty build headless on this machine (a virtual KWin Wayland session: no window on
# the desktop, no sound), takes a screenshot after <seconds> and stops.
#
# Usage: test/desktop/run-headless.sh <seconds> <screenshot.ppm> [ENV=VALUE ...]
#   BIN=<binary>       default: build/x64-dev/dist/reliberty
#   REPLAY=<name|file> input recording from test/replays (e.g. walk-out2)
#   SETUP=<name|file>  setup from test/setups run at gameplay start, before the replay
#                      (e.g. dukes-night-rain)
#   PRESHOT="cmd"      run before the final screenshot (e.g. test/desktop/shot.sh extra shots)
#   PROFILE=<dir>      profile to copy (save/ and profile_settings.bin), default test/profile;
#                      e.g. PROFILE=~/.local/share/reliberty to start from your own latest save
#
# The game runs in build/run-x64/ (portable mode) with a copy of the profile, so your own
# configuration and saves are never touched. The log goes to build/run-x64/reliberty.log, debug
# triggers and outputs to build/run-x64/live (RELIBERTY_LIVE_DIR). Named places for the live file
# `teleport` come from test/locations.txt (RELIBERTY_LOCATIONS).
set -u
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
SECS=$1; SHOT="$(realpath -m "$2")"; shift 2
BIN="${BIN:-$ROOT/build/x64-dev/dist/reliberty}"
RUN="$ROOT/build/run-x64"
LOG="$RUN/reliberty.log"

if pgrep -x reliberty >/dev/null && [ "${FORCE:-0}" != 1 ]; then
    echo "reliberty is already running (yours?); not touching it. FORCE=1 stops it." >&2
    exit 1
fi
pkill -9 -x reliberty 2>/dev/null; pkill -f 'kwin_wayland --virtual.*reliberty-test' 2>/dev/null; sleep 0.5
mkdir -p "$RUN"
cp "$BIN" "$RUN/reliberty"
touch "$RUN/portable.txt"
PROFILE="${PROFILE:-$ROOT/test/profile}"
rm -rf "$RUN/save" && cp -r "$PROFILE/save" "$RUN/save" && cp "$PROFILE/profile_settings.bin" "$RUN/"
export RELIBERTY_LIVE_DIR="$RUN/live"
rm -rf "$RELIBERTY_LIVE_DIR" && mkdir -p "$RELIBERTY_LIVE_DIR"

REPLAY_ENV=()
if [ -n "${REPLAY:-}" ]; then
    replay="$REPLAY"; [ -f "$replay" ] || replay="$ROOT/test/replays/${REPLAY%.txt}.txt"
    REPLAY_ENV=(RELIBERTY_INPUT_REPLAY="$replay")
fi
if [ -n "${SETUP:-}" ]; then
    setup="$SETUP"; [ -f "$setup" ] || setup="$ROOT/test/setups/${SETUP%.txt}.txt"
    REPLAY_ENV+=(RELIBERTY_SETUP="$(realpath "$setup")")
fi

cd "$RUN"
kwin_wayland --virtual --width 1280 --height 720 --socket reliberty-test > "$RUN/kwin.log" 2>&1 &
KWIN=$!
sleep 1.5
env -u DISPLAY WAYLAND_DISPLAY=reliberty-test SDL_VIDEODRIVER=wayland SDL_AUDIODRIVER=dummy \
    RELIBERTY_GAMEFILES="${RELIBERTY_GAMEFILES:-$ROOT/gamefiles}" RELIBERTY_AUTOPRESS=60 \
    RELIBERTY_LOCATIONS="${RELIBERTY_LOCATIONS:-$ROOT/test/locations.txt}" \
    "${REPLAY_ENV[@]}" "$@" ./reliberty > "$LOG" 2>&1 &
GAME=$!
sleep "$SECS"
eval "${PRESHOT:-true}"
"$ROOT/test/desktop/shot.sh" "$SHOT"
kill -9 $GAME 2>/dev/null; kill $KWIN 2>/dev/null; sleep 0.5; kill -9 $KWIN 2>/dev/null
grep "swap #\|\[Crash\] signal\|Game files" "$LOG" | tail -3 | cut -c1-300
