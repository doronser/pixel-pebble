"""Contact sheet, 2x key-frame strips and a GIF from a folder of frames.

    python3 sheet.py DIR [--gif-ms 50] [--scale 1]

Understands renderer output (frame_000.png ... + rest.png) and emulator
captures (f01.png ... + rest.png). Writes DIR/sheet.png, DIR/zoom-NN.png
(4 frames per image, 2x) and DIR/anim.gif.
"""
import argparse
import glob
from PIL import Image

ap = argparse.ArgumentParser()
ap.add_argument("dir")
ap.add_argument("--gif-ms", type=int, default=50, help="ms per frame in the GIF (50 = real time for renderer frames)")
ap.add_argument("--scale", type=int, default=1, help="upscale factor for the GIF (2 for the web)")
ap.add_argument("--max-tiles", type=int, default=40)
a = ap.parse_args()

frames = sorted(glob.glob(f"{a.dir}/frame_*.png")) or sorted(glob.glob(f"{a.dir}/f[0-9]*.png"))
rest = f"{a.dir}/rest.png"
ims = [Image.open(f).convert("RGB") for f in frames]
rest_im = Image.open(rest).convert("RGB") if glob.glob(rest) else None

# Sheet: subsample evenly so it stays readable, always ending on the rest frame.
step = max(1, -(-len(ims) // a.max_tiles))
tiles = ims[::step] + ([rest_im] if rest_im else [])
cols = 8
sheet = Image.new("RGB", (cols * 204, ((len(tiles) + cols - 1) // cols) * 232), (60, 60, 60))
for i, im in enumerate(tiles):
    sheet.paste(im, ((i % cols) * 204, (i // cols) * 232))
sheet.save(f"{a.dir}/sheet.png")

for k in range(0, len(tiles), 4):
    z = Image.new("RGB", (4 * 404, 456), (60, 60, 60))
    for j, im in enumerate(tiles[k:k + 4]):
        z.paste(im.resize((400, 456), Image.NEAREST), (j * 404, 0))
    z.save(f"{a.dir}/zoom-{k:02d}.png")

seq = ims + ([rest_im] if rest_im else [])
if seq:
    if a.scale > 1:
        seq = [im.resize((im.width * a.scale, im.height * a.scale), Image.NEAREST) for im in seq]
    durations = [a.gif_ms] * len(seq)
    durations[-1] = 1500  # hold the resting frame, like the watch does
    seq[0].save(f"{a.dir}/anim.gif", save_all=True, append_images=seq[1:], duration=durations, loop=0, optimize=True)
print(f"{len(ims)} frames (sheet shows every {step}) -> {a.dir}/sheet.png, zoom-*.png, anim.gif")
