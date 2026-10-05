"""PixelLab helper for the sprite-artist subagent (optional; needs PIXELLAB_API_KEY).

    python3 /kit/tools/pixellab.py balance
    python3 /kit/tools/pixellab.py character --image input/photo.jpg --size 64 --view side --out sprites/me.png
    python3 /kit/tools/pixellab.py animate --image sprites/me.png --action "jumps up and lands" \
        --frames 8 --out sprites/me_jump.png

`character` turns a bust portrait into a full-body pixel sprite (portrait-character-pro).
`animate` animates a sprite from a text action (animate-with-text-v3) and writes a
horizontal sprite sheet (frame i at x = i * width). Outputs are snapped to the
Pebble 64-color palette so they drop straight into a scene.

Costs real money per call (a character is ~25 generations; the free trial has 40):
generate once, then reuse the files. Use it only when the concept needs the
person's likeness; draw everything else by hand with sprite.py.
Exit code 2 = no API key configured (draw the sprite by hand with sprite.py instead).
"""
import argparse
import base64
import io
import json
import os
import sys
import time
import urllib.error
import urllib.request

from PIL import Image

API = "https://api.pixellab.ai/v2"
KEY = os.environ.get("PIXELLAB_API_KEY", "")
LEVELS = (0, 85, 170, 255)


def call(method, path, body=None):
    req = urllib.request.Request(API + path, method=method, headers={
        "Authorization": f"Bearer {KEY}", "Content-Type": "application/json"})
    data = json.dumps(body).encode() if body is not None else None
    try:
        with urllib.request.urlopen(req, data, timeout=60) as r:
            return json.loads(r.read())
    except urllib.error.HTTPError as e:
        detail = e.read().decode(errors="replace")[:300]
        if e.code in (401, 402, 403, 429):
            # No key, no credits or rate-limited: tell the caller to draw by hand.
            print(f"pixellab: unavailable (HTTP {e.code}): {detail}. Draw sprites with /kit/tools/sprite.py instead.")
            sys.exit(2)
        sys.exit(f"pixellab: HTTP {e.code}: {detail}")


def b64_image(path, max_side=None):
    im = Image.open(path).convert("RGBA")
    if max_side and max(im.size) > max_side:
        im.thumbnail((max_side, max_side), Image.LANCZOS)
    buf = io.BytesIO()
    im.save(buf, "PNG")
    return {"type": "base64", "base64": base64.b64encode(buf.getvalue()).decode(), "format": "png"}


def wait(job_id, timeout=300):
    start = time.time()
    while time.time() - start < timeout:
        job = call("GET", f"/background-jobs/{job_id}")
        if job.get("status") == "completed":
            return job.get("last_response") or {}
        if job.get("status") == "failed":
            sys.exit(f"pixellab: job failed: {json.dumps(job)[:500]}")
        time.sleep(4)
    sys.exit("pixellab: timed out waiting for the job")


def to_image(item):
    if isinstance(item, dict) and item.get("base64"):
        return Image.open(io.BytesIO(base64.b64decode(item["base64"]))).convert("RGBA")
    url = item.get("url") or item.get("image_url") if isinstance(item, dict) else item
    with urllib.request.urlopen(url, timeout=60) as r:
        return Image.open(io.BytesIO(r.read())).convert("RGBA")


def snap(im):
    px = im.load()
    for y in range(im.height):
        for x in range(im.width):
            r, g, b, a = px[x, y]
            px[x, y] = (LEVELS[(r + 42) // 85], LEVELS[(g + 42) // 85], LEVELS[(b + 42) // 85], 255 if a >= 128 else 0)
    return im


def main():
    ap = argparse.ArgumentParser()
    sub = ap.add_subparsers(dest="cmd", required=True)
    sub.add_parser("balance")
    c = sub.add_parser("character")
    c.add_argument("--image", required=True)
    c.add_argument("--size", type=int, default=64, choices=[16, 32, 48, 64, 128, 160])
    c.add_argument("--view", default="side", choices=["side", "low top-down", "high top-down"])
    c.add_argument("--out", required=True)
    a = sub.add_parser("animate")
    a.add_argument("--image", required=True)
    a.add_argument("--action", required=True)
    a.add_argument("--frames", type=int, default=8)
    a.add_argument("--out", required=True)
    args = ap.parse_args()

    if not KEY:
        print("pixellab: PIXELLAB_API_KEY is not set on this server. Draw sprites with /kit/tools/sprite.py instead.")
        sys.exit(2)

    if args.cmd == "balance":
        print(json.dumps(call("GET", "/balance")))
        return

    if args.cmd == "character":
        job = call("POST", "/portrait-character-pro", {
            "direction": "portrait_to_character", "image": b64_image(args.image, 1024),
            "view": args.view, "result_size": args.size})
        res = wait(job["background_job_id"])
        images = res.get("images") or []
        if not images:
            sys.exit(f"pixellab: no images in the result: {json.dumps(res)[:300]}")
        # Keep every candidate; the first is written to --out, the rest next to it.
        base, ext = os.path.splitext(args.out)
        for i, item in enumerate(images):
            path = args.out if i == 0 else f"{base}-{i}{ext}"
            snap(to_image(item)).save(path)
        print(f"wrote {len(images)} image(s): {args.out}" + (f" (+ {base}-1{ext}...)" if len(images) > 1 else "")
              + ". Check it's a full-body sprite on a transparent background before using it.")
        return

    if args.cmd == "animate":
        frames = max(4, min(16, args.frames // 2 * 2))
        job = call("POST", "/animate-with-text-v3", {
            "first_frame": b64_image(args.image, 256), "action": args.action,
            "frame_count": frames, "no_background": True})
        res = wait(job["background_job_id"])
        ims = [snap(to_image(i)) for i in res["images"]]
        w, h = ims[0].size
        sheet = Image.new("RGBA", (w * len(ims), h))
        for i, im in enumerate(ims):
            sheet.paste(im, (i * w, 0))
        sheet.save(args.out)
        print(f"wrote {args.out}: {len(ims)} frames of {w}x{h}")


if __name__ == "__main__":
    main()
