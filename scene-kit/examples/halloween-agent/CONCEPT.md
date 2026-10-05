# Concept — "Bone Bat Neon"

The picture: a Halloween couple (skull face paint, top hat) at night, holding a
rose and a skeleton-bat prop, with a glowing neon horse on the left, a little
jack-o'-lantern on a pole and a warm-lit wooden saloon on the right.

`bg.png` = the picture at a 100x100 art grid (no side crop) with 14 art px (28 px)
of extra night sky on top, so the time has a clean black sky to hang in.
Lighter ordered dither (28) so faces read cleanly.

## Where the data lives

| Data | In the scene | Why |
|---|---|---|
| **Time** | A **neon sign** in the night sky, top centre (y≈4–34), pink neon tubes (`RichBrilliantLavender` fill, `Purple` 2px glow outline). Custom per-glyph layout: 24 px advance, 12 px colon → ~108 px wide, centred. | The whole scene is lit by neon (the horse); a neon sign over the party is natural and gives max contrast on black. |
| **Date** | Tiny text (scale 2, `Rajah`) on a small hanging wooden **saloon sign** under the balcony railing (x≈138–196, y≈50–64). | Saloons have signs. |
| **Battery** | The saloon's **three lit windows**: >66% all lit, >33% two, >10% one, else dark. Unlit panes are darkened 2 steps via a window mask. Charging: during events windows light up in turn; at rest the next dark window glows dimly ("warming up"). | Lights going out as the night runs down. |
| **Bluetooth off** | The **neon horse is unplugged**: its pixels darken 2 steps, its glint shimmer stops, and the jack-o'-lantern's embers stop rising. | Visible, but tasteful and in-world. |

## Minute event — the bone bat steals the old digits (3200 ms)

The skeleton bat prop comes to life (sprite: bone-white, grey membrane, pink eyes,
3 wing frames, 24x11 art px, black outline so it reads over the building).

| ms | What happens |
|---|---|
| 0–300 | Anticipation: the digits that are about to change buzz (neon flicker, 2px jitter). |
| 300–1800 | Bat enters from the right over the saloon, swoops on an arc up to the sign (low point at digit height), flies right→left along the row and **bites each changed digit** as it passes its slot; the grabbed digit lifts off and trails behind the bat (it follows the bat's path delayed by 120 ms × chain index, so a 3-digit change becomes a dangling chain). The bat climbs out over the horse's head off the top-left. Wing frames cycle every 100 ms. |
| grab+0 | Where a digit was ripped out, the **unlit glass tube** of the new digit is left (dark `ImperialPurple`). A few sparks spray from the socket (secondary action). |
| grab+350 → +750 | The new digit's neon **ignites with a flicker** (on/off/on/off/on), first full frame is a white flash, then steady pink. Staggered left→right naturally because the bat moves right→left… so ignition is staggered by slot. |
| 1800–3200 | Sparks fall and fade, sign steady, ambient life continues. Rest frame = clean sign. |

Unchanged digits never move except a 2px wobble when the bat's wing brushes past them.

**Tap**: the bat does the same fly-through but only brushes the digits (they
wobble, nothing is taken) — a playful fly-by.
**Launch**: the neon sign powers up: all digits go from unlit tubes to lit with a
staggered flicker left→right, sparks, the horse's neon ramps up.

## Ambient loops (whole event)

1. Glints sliding along the neon horse (`fx_shimmer` on the neon mask) — only when connected.
2. The jack-o'-lantern flame flickers and tiny embers rise from it (connected only).
3. Lit saloon windows flicker gently (a pane brightens for a frame now and then).
