# Result — "Bone Bat Neon"

A Halloween night scene: the couple in skull paint and top hat, the neon horse,
a jack-o'-lantern on a pole and a warm-lit saloon. Captures: `captures/final/`
(minute event), plus `captures/btoff/` (forced-disconnected test build).

## What I built

- **Background**: `tools/make_bg.py` puts the picture on a 100x100 art grid, so the
  sides aren't cropped. It adds 28 px of night sky on top and uses a lighter ordered
  dither (28) so the faces stay clean.
- **Time**: a pink neon sign hanging from two wires in the sky. It uses `pixel_time`
  at 32 px with a 2 px purple glow outline. Each glyph is placed individually
  (30 px per digit, 14 px for the colon), so the sign is 134 px wide and fully on
  screen at rest.
- **Minute event (3.2 s)**: the skeleton-bat prop comes alive.
  - 0–300 ms: the digits about to change buzz (flicker and jitter).
  - The bat (3-frame bone sprite with pink eyes) swoops up from the saloon and flies
    right to left along the sign.
  - As its mouth reaches each changed digit, that digit flashes white and gets
    ripped out with a spray of sparks. It then dangles below the bat and follows the
    bat's path with a delay, so several changed digits form a chain. Pulled from its
    socket, the carried tube sputters and goes dark as it is flown off over the
    horse's head.
  - Each emptied socket shows the new digit as dark glass. 350 ms later that digit
    lights up with a flicker (white first strike, then steady pink) and more sparks.
  - Unchanged digits only wobble 2 px when a wing brushes them.
- **Tap**: the bat does a fly-by and the digits wobble; nothing is taken.
  **Launch**: every tube starts dark and lights up left to right, and the neon horse
  warms up.
- **Date**: `fx_tiny_text` at scale 2 in Rajah on a small wooden sign hanging from
  the saloon balcony.
- **Battery**: the saloon's windows. Checked in the emulator at 100, 50, 20 and 5%:
  - over 66%: upstairs windows bright plus both ground-floor panes;
  - 34–66%: upstairs dark;
  - 11–33%: the right ground-floor panes go dark too;
  - 10% or less: all windows dark.

  When charging, the windows light up in turn during events, and at rest the next
  dark window glows dimly.
- **Bluetooth off**: the neon horse is "unplugged". Its pixels darken 2 steps, its
  glints stop, and the lantern's embers stop.
- **Ambient**: glints run along the neon horse (`fx_shimmer` on a mask), the
  jack-o'-lantern flickers and throws rising embers, and lit windows flicker now
  and then.

## Iterations

1. v1: the digits were cramped and too close to the top edge. Fixed with individual
   glyph placement and TIME_Y=6. Added the white flash on the bite, and made carried
   digits die out so the old time visibly leaves.
2. v2/v3: widened the digit advance to 30 and slowed the bat a little. Split the
   battery windows into three clearly different groups (the small upstairs panes
   were too subtle) and brightened the lit upstairs panes. Checked Bluetooth off with
   a forced build, because the emulator's phone sim reconnects right away.
3. final: spaced out the carried-digit chain (190 ms lag, 6 px step) so multi-digit
   changes don't overlap into a blob.

## What I'd improve

- The bat is small (48x22) next to 32 px digits. A bigger sprite with 4 wing frames
  and a clearer "bite" pose (open jaw) would sell the grab better.
- When several digits change, carried digits can still overlap the remaining lit
  digits for a frame or two while the chain forms.
- The date sign is plain. A carved-wood texture or small hanging chains would make
  it feel more like part of the saloon.
- In the emulator's colour conversion the neon pink looks a bit pastel. A brighter
  core with a magenta glow might read as more "neon", but the pale fill was kept for
  legibility.
