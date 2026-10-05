#!/bin/bash
# Fast, frame-exact preview of a living-scene watchface, rendered on the host
# (no emulator). Compiles the project's src/c/*.c with renderer/host.c.
#
#   render.sh PROJECT_DIR OUT_DIR [render args...]
#
# Render args (see host.c): --event minute|tap|launch --time HH:MM --prev HH:MM
#   --date YYYY-MM-DD --battery N --charging --bt on|off --12h --step MS --rest-only --raw-colors
# Colors are corrected to how the real display looks (like `pebble screenshot`)
# unless --raw-colors. Writes OUT_DIR/frame_NNN.png + rest.png. Exit code 3 = the scene uses a Pebble
# call the host renderer doesn't implement (use the emulator capture instead).
set -e
HERE="$(cd "$(dirname "$0")" && pwd)"
PROJECT="$(cd "$1" && pwd)"; OUT="$2"; shift 2
GEN="$PROJECT/build-host"
mkdir -p "$GEN/sdk"

SDK_INC=$(ls -d /root/.local/share/pebble-sdk/SDKs/current/sdk-core/pebble/emery/include 2>/dev/null || true)
[ -n "$SDK_INC" ] || { echo "render: Pebble SDK headers not found"; exit 1; }
if [ ! -f "$GEN/sdk/pebble.h" ]; then
  cp "$SDK_INC"/*.h "$GEN/sdk/"
  # The SDK poisons stdio calls for watch code; the host renderer needs them.
  echo "#pragma once" > "$GEN/sdk/pebble_warn_unsupported_functions.h"
  # The SDK declares its own struct tm and time functions; on the host we use libc's.
  python3 - "$GEN/sdk/pebble.h" <<'PY'
import re, sys
p = sys.argv[1]; s = open(p).read()
s = re.sub(r"struct tm \{.*?\n\};\n", "", s, count=1, flags=re.S)
for decl in ["size_t strftime(char* s, size_t maxsize, const char* format, const struct tm* tm_p);",
             "struct tm *localtime(const time_t *timep);", "struct tm *gmtime(const time_t *timep);",
             "time_t mktime(struct tm *tb);", "time_t time(time_t *tloc);"]:
    s = s.replace(decl, "")
open(p, "w").write(s)
PY
fi
python3 "$HERE/gen_resources.py" "$PROJECT" "$GEN" > /dev/null

DEFS="-DPBL_HOST_RENDER -DRELEASE -DPBL_PLATFORM_EMERY -DPBL_COLOR -DPBL_RECT -DPBL_MICROPHONE -DPBL_SMARTSTRAP -DPBL_HEALTH -DPBL_SMARTSTRAP_POWER -DPBL_COMPASS -DPBL_TOUCH -DPBL_RGB_BACKLIGHT -DPBL_SPEAKER -DPBL_DISPLAY_WIDTH=200 -DPBL_DISPLAY_HEIGHT=228 -DPBL_SDK_3"
if ! gcc -O2 -w $DEFS -I"$GEN" -I"$GEN/sdk" -I"$PROJECT/src/c" -I"$HERE" \
     "$PROJECT"/src/c/*.c "$HERE/host.c" -lm -o "$GEN/render" 2> "$GEN/compile.log"; then
  if grep -q "undefined reference" "$GEN/compile.log"; then
    echo "render: the scene uses Pebble calls the host renderer doesn't implement:"
    grep -o "undefined reference to \`[a-z_0-9]*'" "$GEN/compile.log" | sort -u | sed 's/^/  /'
    echo "Use tools/capture.sh (emulator) for this scene, or avoid those calls."
    exit 3
  fi
  echo "render: compile failed:"; grep -E "error" "$GEN/compile.log" | head -20; exit 1
fi
rm -rf "$OUT"; mkdir -p "$OUT"
"$GEN/render" --out "$OUT" "$@"
