#!/bin/bash
# screen.sh <out.png>: screenshot of the headless screen as shown, imgui overlays included (the
# cheats menu, the profiler). Only from a run of run-headless.sh with SCREEN=1 (e.g. in PRESHOT):
# KWin hands screenshots only to its own D-Bus session.
OUT="$(realpath -m "$1")"
WAYLAND_DISPLAY=reliberty-test QT_QPA_PLATFORM=wayland timeout 20 spectacle -b -n -f -o "$OUT" >/dev/null 2>&1
[ -f "$OUT" ] || { echo "no screenshot (run-headless.sh without SCREEN=1?)" >&2; exit 1; }
