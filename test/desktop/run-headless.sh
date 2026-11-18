#!/bin/bash
# Runs a reliberty build headless on this machine (a virtual KWin Wayland session: no window on
# the desktop, no sound), takes a screenshot after <seconds> and stops.
#
# Usage: test/desktop/run-headless.sh <seconds> <screenshot.ppm> [ENV=VALUE ...]
#   BIN=<binary>       default: build/x64-dev/dist/reliberty
#   REPLAY=<name|file> input recording from test/replays (e.g. walk-out2)
#   PRESHOT="cmd"      run before the final screenshot (e.g. test/desktop/shot.sh extra shots)
#
# The game runs in build/run-x64/ (portable mode) with a copy of test/profile, so your own
# configuration and saves are never touched. The log goes to build/run-x64/reliberty.log.
set -u
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
SECS=$1; SHOT="$(realpath -m "$2")"; shift 2
BIN="${BIN:-$ROOT/build/x64-dev/dist/reliberty}"
RUN="$ROOT/build/run-x64"
LOG="$RUN/reliberty.log"

pkill -9 -x reliberty 2>/dev/null; pkill -f 'kwin_wayland --virtual.*reliberty-test' 2>/dev/null; sleep 0.5
mkdir -p "$RUN"
cp "$BIN" "$RUN/reliberty"
touch "$RUN/portable.txt"
rm -rf "$RUN/save" && cp -r "$ROOT/test/profile/." "$RUN/"
rm -f /tmp/reliberty_screenshot /tmp/reliberty_screenshot.ppm /tmp/reliberty_trace

REPLAY_ENV=()
if [ -n "${REPLAY:-}" ]; then
    replay="$REPLAY"; [ -f "$replay" ] || replay="$ROOT/test/replays/${REPLAY%.txt}.txt"
    REPLAY_ENV=(RELIBERTY_INPUT_REPLAY="$replay")
fi

cd "$RUN"
kwin_wayland --virtual --width 1280 --height 720 --socket reliberty-test > "$RUN/kwin.log" 2>&1 &
KWIN=$!
sleep 1.5
env -u DISPLAY WAYLAND_DISPLAY=reliberty-test SDL_VIDEODRIVER=wayland SDL_AUDIODRIVER=dummy \
    RELIBERTY_GAMEFILES="${RELIBERTY_GAMEFILES:-$ROOT/gamefiles}" RELIBERTY_AUTOPRESS=60 \
    "${REPLAY_ENV[@]}" "$@" ./reliberty > "$LOG" 2>&1 &
GAME=$!
sleep "$SECS"
eval "${PRESHOT:-true}"
"$ROOT/test/desktop/shot.sh" "$SHOT"
kill -9 $GAME 2>/dev/null; kill $KWIN 2>/dev/null; sleep 0.5; kill -9 $KWIN 2>/dev/null
grep "swap #\|\[Crash\] signal\|Game files" "$LOG" | tail -3 | cut -c1-300
