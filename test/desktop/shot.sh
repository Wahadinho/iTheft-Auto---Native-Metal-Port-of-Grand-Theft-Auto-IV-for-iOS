#!/bin/bash
# shot.sh <out.ppm>: screenshot of the running game (frontbuffer, after the display gamma ramp).
# Works for any build with debug tools: the game watches /tmp/reliberty_screenshot.
OUT=$1
rm -f /tmp/reliberty_screenshot.ppm; touch /tmp/reliberty_screenshot
for i in $(seq 200); do [ -f /tmp/reliberty_screenshot.ppm ] && break; sleep 0.05; done
sleep 0.1
mv /tmp/reliberty_screenshot.ppm "$OUT" 2>/dev/null || { echo "no screenshot (is the game running a dev build?)" >&2; exit 1; }
