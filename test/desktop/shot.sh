#!/bin/bash
# shot.sh <out.ppm>: screenshot of the running game (dev build; the frontbuffer after the display
# gamma ramp). Uses the game's live directory: $RELIBERTY_LIVE_DIR, else ~/.local/share/reliberty/debug.
OUT=$1
LIVE="${RELIBERTY_LIVE_DIR:-${XDG_DATA_HOME:-$HOME/.local/share}/reliberty/debug}"
mkdir -p "$LIVE"
rm -f "$LIVE/screenshot.ppm"; touch "$LIVE/screenshot"
for i in $(seq 200); do [ -f "$LIVE/screenshot.ppm" ] && break; sleep 0.05; done
sleep 0.1
mv "$LIVE/screenshot.ppm" "$OUT" 2>/dev/null || { echo "no screenshot (is the game running a dev build?)" >&2; exit 1; }
