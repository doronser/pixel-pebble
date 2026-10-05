#!/bin/bash
# Fast preview with the host renderer: every frame, exact, in seconds.
# Run from the job directory (the one containing project/).
#
#   /kit/tools/preview.sh NAME            minute event (10:08 -> 10:09) + tap + launch + states
#   /kit/tools/preview.sh NAME --quick    minute event only
#
# Output: captures/NAME/<event>/{frame_*.png,rest.png,sheet.png,zoom-*.png,anim.gif}
#         captures/NAME/states.png  (rest frame: normal · battery 15% · charging · phone disconnected)
# Also renders a worst-case minute (09:59 -> 10:00, every digit changes) into
# captures/NAME/minute-worst/.
set -e
KIT=${KIT:-/kit}
NAME=${1:?usage: preview.sh NAME [--quick]}; QUICK=$2
PROJECT=${PROJECT:-$PWD/project}
OUT=$PWD/captures/$NAME
mkdir -p "$OUT"
R="$KIT/renderer/render.sh"
DATE=2026-10-31

"$R" "$PROJECT" "$OUT/minute" --event minute --prev 10:08 --time 10:09 --date $DATE
python3 "$KIT/tools/sheet.py" "$OUT/minute" > /dev/null
if [ "$QUICK" != "--quick" ]; then
  "$R" "$PROJECT" "$OUT/minute-worst" --event minute --prev 09:59 --time 10:00 --date $DATE > /dev/null
  python3 "$KIT/tools/sheet.py" "$OUT/minute-worst" > /dev/null
  "$R" "$PROJECT" "$OUT/tap" --event tap --time 10:09 --date $DATE > /dev/null
  python3 "$KIT/tools/sheet.py" "$OUT/tap" > /dev/null
  "$R" "$PROJECT" "$OUT/launch" --event launch --time 10:09 --date $DATE > /dev/null
  python3 "$KIT/tools/sheet.py" "$OUT/launch" > /dev/null
  for s in "normal:" "battery15:--battery 15" "charging:--battery 50 --charging" "bt-off:--bt off"; do
    n=${s%%:*}; args=${s#*:}
    "$R" "$PROJECT" "$OUT/state-$n" --event minute --prev 10:08 --time 10:09 --date $DATE --rest-only $args > /dev/null
  done
  python3 - "$OUT" <<'PY'
import sys
from PIL import Image
out = sys.argv[1]
names = ["normal", "battery15", "charging", "bt-off"]
z = Image.new("RGB", (4 * 404, 456), (60, 60, 60))
for i, n in enumerate(names):
    z.paste(Image.open(f"{out}/state-{n}/rest.png").convert("RGB").resize((400, 456), Image.NEAREST), (i * 404, 0))
z.save(f"{out}/states.png")
PY
fi
echo "preview -> $OUT"
echo "  look at: $OUT/minute/sheet.png, $OUT/minute/zoom-*.png$( [ "$QUICK" != "--quick" ] && echo ", $OUT/minute-worst/sheet.png, $OUT/states.png")"
