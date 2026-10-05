"""Overlay a labelled coordinate grid on a 200x228 image, scaled 3x, to find positions.

    python tools/grid.py resources/images/bg.png /tmp/grid.png [--step 10]
"""
import sys
from PIL import Image, ImageDraw
src, dst = sys.argv[1], sys.argv[2]
step = int(sys.argv[4]) if len(sys.argv) > 4 else 10
im = Image.open(src).convert("RGB")
S = 3
big = im.resize((im.width * S, im.height * S), Image.NEAREST)
d = ImageDraw.Draw(big)
for v in range(0, im.height, step):
    d.line((0, v * S, big.width, v * S), fill=(255, 0, 0) if v % 50 == 0 else (110, 0, 0))
    d.text((2, v * S), str(v), fill=(255, 255, 0))
for u in range(0, im.width, step):
    d.line((u * S, 0, u * S, big.height), fill=(255, 0, 0) if u % 50 == 0 else (110, 0, 0))
    d.text((u * S + 1, big.height - 10), str(u), fill=(255, 255, 0))
big.save(dst)
print("wrote", dst)
