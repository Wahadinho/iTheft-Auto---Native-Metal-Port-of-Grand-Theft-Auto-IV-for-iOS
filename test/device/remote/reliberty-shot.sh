#!/bin/bash
# On the device: reliberty-shot.sh <live dir> <out.ppm> - screenshot of the running (dev build) game.
LIVE=$1; OUT=$2
rm -f "$LIVE/screenshot.ppm"; touch "$LIVE/screenshot"
for i in $(seq 200); do [ -f "$LIVE/screenshot.ppm" ] && break; sleep 0.05; done
sleep 0.15
mv "$LIVE/screenshot.ppm" "$OUT" 2>/dev/null && echo "ok $OUT" || echo "no screenshot"
