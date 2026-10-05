#!/bin/bash
# Final check on the real firmware: build a slow-motion test build, run it in
# the emery emulator and sample the minute event into a contact sheet. Slow
# (about a minute); use preview.sh (host renderer) while iterating.
#
#   /kit/tools/capture.sh NAME [FRAMES]   -> captures/NAME/sheet.png, zoom-*.png, rest.png
#
# Run from the job directory. The test build (STAGE_SLOWMO=10) plays minute
# events back to back with a fake clock, so ~36 screenshots cover one event.
# The emulator is left running between captures (faster next time).
set -e
KIT=${KIT:-/kit}
JOB=$PWD
cd "${PROJECT:-$PWD/project}"
NAME=${1:-cap}; FRAMES=${2:-24}; OUT=$JOB/captures/$NAME
mkdir -p "$OUT"; rm -f "$OUT"/*.png
sed -i 's/^#define STAGE_SLOWMO 1$/#define STAGE_SLOWMO 10/' src/c/stage.h
if ! pebble build > "$OUT/build.log" 2>&1; then
  sed -i 's/^#define STAGE_SLOWMO 10$/#define STAGE_SLOWMO 1/' src/c/stage.h
  grep -E "error|Error" "$OUT/build.log" | head -20; echo "BUILD FAILED (see $OUT/build.log)"; exit 1
fi
sed -i 's/^#define STAGE_SLOWMO 10$/#define STAGE_SLOWMO 1/' src/c/stage.h
# There's one emulator per container and builds run concurrently: take turns.
exec 9> "${EMULATOR_LOCK:-/tmp/pebble-emulator.lock}"
echo "waiting for the emulator..."; flock 9
timeout 180 pebble install --emulator emery 2>&1 | tail -1
sleep 8
pebble screenshot --no-open --emulator emery "$OUT/rest.png" >/dev/null 2>&1
for i in $(seq -w 1 "$FRAMES"); do pebble screenshot --no-open --emulator emery "$OUT/f$i.png" >/dev/null 2>&1; done
python3 "$KIT/tools/sheet.py" "$OUT" --gif-ms 110
