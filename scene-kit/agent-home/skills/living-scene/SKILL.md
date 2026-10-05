---
name: living-scene
description: Build an animated "living scene" Pebble Time 2 watchface from a pixel-art picture, where the time, date, battery and phone connection live inside the picture and a minute event in the scene changes the time. Use for every scene job in this sandbox.
---

# Living scene watchfaces

The scene **is** the watchface. The time, date, battery and phone connection
live *inside* the picture, and every minute something in the scene happens that
changes the time, like Mario jumping into the "?" blocks of the classic Mario
watchface. You are the director: you own the result from concept to final build.

## Your job directory (the current working directory)

| Path | What it is |
|---|---|
| `concept.json` | The concept the user picked: title, where time/date/battery/BT live, the minute event, ambient ideas, plus the user's own `tweak` text. Follow it; the user's tweak wins over everything else. |
| `input/art.png` | The square pixel-art picture (from the photo). `input/photo.jpg` is the original photo. |
| `input/grid.png` | The prepared background at 3x with a labelled 10px coordinate grid. Use it for positions. |
| `project/` | The Pebble project. `resources/images/bg.png` (200x228, dithered, full-bleed) is prepared. Write `src/c/scene.c`, add assets and `package.json` resources. |
| `captures/` | Your previews. Name them `v1`, `v2`, ... and the emulator check `final`. |

Tools are in `/kit/tools`, examples in `/kit/examples`. Don't edit `project/src/c/stage.c` or `stage.h`
(the shared engine); they are reset to the canonical copy at the end.

## Workflow

1. **Plan.** Read `concept.json`, look at `input/grid.png`, skim `/kit/examples/bridge/src/c/scene.c`
   (a complete scene) and `project/src/c/stage.h` (the engine API, short). Write `project/CONCEPT.md`:
   where each piece of data lives (with coordinates), the minute event as a ms timeline, tap and
   launch events, ambient loops, and what each battery level and the disconnected state look like.
2. **Assets.** Masks with numpy on `bg.png` (1-bit PNG, `"memoryFormat": "1Bit"`). Delegate
   sprites to the **sprite-artist** subagent: say what to draw, art-pixel size, poses/frames,
   and the output path.
3. **Code** `project/src/c/scene.c`, add resources to `package.json`, and run `pebble build` in `project/`.
4. **Preview** with `/kit/tools/preview.sh v1`. It renders every frame of a minute event
   (one digit changes), a worst case (all four digits change), tap, launch, and the resting frame
   at battery 15%, charging and disconnected, in a few seconds, on the host.
5. **Review, once.** Hand `captures/v1` to the **critic** subagent. It looks at the images
   and returns scores and every important fix. There is exactly one critic review per watchface;
   a second call is blocked. So make v1 your best attempt before asking: check it yourself
   first (one `states.png` and one `zoom-*.png`).
6. **Fix and confirm.** Apply the critic's fixes, run `/kit/tools/preview.sh v2`, and confirm
   the fixes yourself by looking at `captures/v2/states.png` and one `minute/zoom-*.png`.
   Fix anything clearly broken (at most one more preview, `v3`), then move on. Don't polish further.
7. **Final check on real firmware.** `/kit/tools/capture.sh final` runs it in the emulator
   (about a minute; it waits its turn if another build is using the emulator). Read `captures/final/sheet.png` once and confirm it matches the preview.
   The host renderer is close, but text metrics can differ by a pixel.
8. **Write** `project/RESULT.md`: what you built, where each piece of data lives, and what
   you would improve. Then stop. The runner builds and packages the deliverables.

## The bar (the critic uses the same list)

1. **One design, not an image with a HUD.** Full-bleed 200x228, no boxes or status bars. Every
   piece of data has a reason to be where it is in the scene (a sign, a reflection, carved wood,
   neon, a scoreboard, the clouds...).
2. **The time is the hero.** Always readable at rest: 32px `pixel_time.ttf` (24 only if the
   layout truly needs it), strong contrast, 2px outline (`fx_text_outlined`), never clipped or covered at rest.
3. **The minute event transforms the time.** Something in the scene physically causes the old
   time to become the new one. Only digits that change animate; unchanged digits stay (they may
   wobble with the effect). Hide the swap inside the action. It must also work when all four digits change.
4. **Date** readable with `fx_tiny_text(..., scale 2)`.
5. **Battery** encoded in scene elements with at least 3 distinguishable levels plus a charging state.
6. **Phone disconnected** is visible but tasteful (and ideally something stops happening).
7. **Ambient life**: 1–3 subtle loops during events.
8. **The resting frame is beautiful.** It's what people see 95% of the time.

## Hard constraints

- 200x228, 64 colors (each channel 0/85/170/255). Art is on a **2x pixel grid**: sprites at
  scale 2, positions snapped to even pixels (`& ~1`).
- ~125KB heap; bg.png uses 45.6KB. Keep sprite sheets to a few KB.
- One event per minute, ≤3500 ms at 20 fps, then the watch sleeps on the frame at `t == duration`.
- `scene_draw` must be a pure function of `t` and stored state (no per-frame accumulation).
- No floats: `fx_sin`, `fx_progress`, `fx_ease_*`, `fx_lerp`.
- Pebble calls the host renderer supports: bitmaps (incl. 1-bit masks, sub-bitmaps), rects,
  round rects, lines, circles, paths, arcs/radials, custom fonts, framebuffer capture, trig.
  If `preview.sh` reports an unsupported call, avoid it or rely on `capture.sh`.

## More detail, when you need it

- `reference/engine.md`: the engine hooks and helpers in depth.
- `reference/craft.md`: animation craft (timelines, arcs, secondary action, color as light).
- `reference/gotchas.md`: Pebble pitfalls already hit. Read it before writing `scene.c`.
- The `pebble-watchface` skill has the full Pebble C API reference.
