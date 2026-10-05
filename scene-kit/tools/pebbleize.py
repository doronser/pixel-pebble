"""Turn square art into a full-bleed 200x228 Pebble background.

    python tools/pebbleize.py IN.png OUT.png [--grid 114] [--dither 28] [--boost 1.35]

Downsamples to a grid x grid "pixel art" resolution, boosts saturation, applies
ordered (Bayer 4x4) dithering onto Pebble's 64-color palette, upscales 2x with
nearest-neighbor (228x228) and trims 14px each side to 200x228. Ordered
dithering is stable between frames, unlike error diffusion, which matters for
anything that animates.
"""
import argparse
import numpy as np
from PIL import Image, ImageEnhance

LEVELS = (0, 85, 170, 255)
B4 = np.array([[0, 8, 2, 10], [12, 4, 14, 6], [3, 11, 1, 9], [15, 7, 13, 5]]) / 16 - 0.5


def pebble_palette():
    pal = [c for r in LEVELS for g in LEVELS for b in LEVELS for c in (r, g, b)]
    img = Image.new("P", (1, 1))
    img.putpalette(pal + [0] * (768 - len(pal)))
    return img


def snap(img, dither=64):
    a = np.asarray(img.convert("RGB"), dtype=float)
    h, w, _ = a.shape
    if dither:
        a = a + np.tile(B4, (h // 4 + 1, w // 4 + 1))[:h, :w, None] * dither
    out = Image.fromarray(np.clip(a, 0, 255).astype("uint8"))
    return out.quantize(palette=pebble_palette(), dither=Image.Dither.NONE).convert("RGB")


if __name__ == "__main__":
    ap = argparse.ArgumentParser()
    ap.add_argument("src"); ap.add_argument("dst")
    ap.add_argument("--grid", type=int, default=114)
    ap.add_argument("--dither", type=int, default=28)
    ap.add_argument("--boost", type=float, default=1.35)
    a = ap.parse_args()
    img = Image.open(a.src).convert("RGB")
    side = min(img.size)
    img = img.crop(((img.width - side) // 2, (img.height - side) // 2, (img.width + side) // 2, (img.height + side) // 2))
    small = img.resize((a.grid, a.grid), Image.BOX)
    small = ImageEnhance.Contrast(ImageEnhance.Color(small).enhance(a.boost)).enhance(1.1)
    big = snap(small, a.dither).resize((a.grid * 2, a.grid * 2), Image.NEAREST)
    x0 = (big.width - 200) // 2
    big.crop((x0, 0, x0 + 200, 228)).save(a.dst)
    print("wrote", a.dst)
