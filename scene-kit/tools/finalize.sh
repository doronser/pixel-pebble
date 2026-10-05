#!/bin/bash
# Package a finished scene into web-ready deliverables. Run by the scene runner
# after the agent finishes (not by the agent).
#
#   finalize.sh JOB_DIR OUT_DIR
#
# OUT_DIR gets: watchface.pbw, minute.gif / tap.gif / launch.gif (2x, real time),
# rest.png, state-battery15.png, state-charging.png, state-bt-off.png, manifest.json
set -e
KIT=${KIT:-/kit}
JOB=$(cd "$1" && pwd); OUT=$2
PROJECT=$JOB/project
mkdir -p "$OUT"

# The engine is shared across watchfaces: always build with the canonical copy.
cp "$KIT/engine/stage.c" "$KIT/engine/stage.h" "$PROJECT/src/c/"

(cd "$PROJECT" && pebble build > "$OUT/build.log" 2>&1) || { echo "finalize: pebble build failed"; tail -20 "$OUT/build.log"; exit 1; }
PBW=$(find "$PROJECT/build" -maxdepth 1 -name '*.pbw' | head -1)
[ -n "$PBW" ] || { echo "finalize: no .pbw produced"; exit 1; }
cp "$PBW" "$OUT/watchface.pbw"

R="$KIT/renderer/render.sh"
DATE=$(date +%F)
TMP=$(mktemp -d)
previews=true
render() {  # name, args...
  local name=$1; shift
  if ! "$R" "$PROJECT" "$TMP/$name" --date "$DATE" "$@" > "$TMP/$name.log" 2>&1; then
    previews=false
    cat "$TMP/$name.log"
    return 1
  fi
}

if render minute --event minute --prev 10:08 --time 10:09; then
  python3 "$KIT/tools/sheet.py" "$TMP/minute" --scale 2 > /dev/null
  cp "$TMP/minute/anim.gif" "$OUT/minute.gif"
  cp "$TMP/minute/rest.png" "$OUT/rest.png"
  render tap --event tap --time 10:09 && python3 "$KIT/tools/sheet.py" "$TMP/tap" --scale 2 > /dev/null && cp "$TMP/tap/anim.gif" "$OUT/tap.gif"
  render launch --event launch --time 10:09 && python3 "$KIT/tools/sheet.py" "$TMP/launch" --scale 2 > /dev/null && cp "$TMP/launch/anim.gif" "$OUT/launch.gif"
  for s in "battery15:--battery 15" "charging:--battery 50 --charging" "bt-off:--bt off"; do
    n=${s%%:*}; args=${s#*:}
    render "state-$n" --event minute --prev 10:08 --time 10:09 --rest-only $args && cp "$TMP/state-$n/rest.png" "$OUT/state-$n.png"
  done
fi
if [ "$previews" = false ] && [ -f "$JOB/captures/final/anim.gif" ]; then
  # The host renderer couldn't run this scene; fall back to the emulator capture.
  cp "$JOB/captures/final/anim.gif" "$OUT/minute.gif"
  cp "$JOB/captures/final/rest.png" "$OUT/rest.png"
fi
rm -rf "$TMP"

python3 - "$OUT" "$JOB" <<'PY'
import json, os, sys
out, job = sys.argv[1], sys.argv[2]
concept = {}
try:
    concept = json.load(open(os.path.join(job, "concept.json")))
except Exception:
    pass
files = sorted(f for f in os.listdir(out) if not f.endswith(".log") and f != "manifest.json")
json.dump({"files": files, "title": concept.get("title", "Living scene")}, open(os.path.join(out, "manifest.json"), "w"), indent=2)
print("finalized:", ", ".join(files))
PY
