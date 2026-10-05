"""Build a horizontal sprite sheet PNG (with alpha) from ASCII-art frames.

    python tools/sprite.py sprites/bat.json resources/images/bat.png [--preview /tmp/bat.png]

JSON format:
  {
    "scale": 2,                      # watch pixels per art pixel (match the 2x background grid)
    "palette": {".": null, "K": [0,0,0], "W": [255,255,255]},
    "frames": [ ["..KK..", ".KWWK.", ...], [...] ]   # all frames the same size
  }
Colors should be Pebble colors (each channel one of 0, 85, 170, 255). Frame i
sits at x = i * frame_width in the sheet; cut it with gbitmap_create_as_sub_bitmap.
"""
import json, sys
from PIL import Image
spec = json.load(open(sys.argv[1]))
scale = spec.get("scale", 2)
frames = spec["frames"]
h, w = len(frames[0]), len(frames[0][0])
sheet = Image.new("RGBA", (w * len(frames), h))
for i, rows in enumerate(frames):
    assert len(rows) == h and all(len(r) == w for r in rows), f"frame {i} size mismatch"
    for y, row in enumerate(rows):
        for x, ch in enumerate(row):
            c = spec["palette"].get(ch)
            if c is not None:
                sheet.putpixel((i * w + x, y), tuple(c) + (255,))
sheet = sheet.resize((sheet.width * scale, sheet.height * scale), Image.NEAREST)
sheet.save(sys.argv[2])
print(f"wrote {sys.argv[2]}: {len(frames)} frames of {w*scale}x{h*scale}")
if "--preview" in sys.argv:
    p = Image.new("RGBA", sheet.size, (0, 85, 170, 255)); p.alpha_composite(sheet)
    p.resize((p.width * 4, p.height * 4), Image.NEAREST).save(sys.argv[sys.argv.index("--preview") + 1])
