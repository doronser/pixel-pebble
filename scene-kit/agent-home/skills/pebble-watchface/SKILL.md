---
name: pebble-watchface
description: Pebble C SDK reference for the emery platform (Pebble Time 2, 200x228, 64 colors). Graphics, bitmaps, fonts, paths, time and battery APIs and animation patterns. Use when you need an API detail while writing scene code.
---

# Pebble C SDK reference (emery)

Screen 200x228, 64 colors, rectangular. C only, no floating point in hot paths
(use `sin_lookup`/`cos_lookup`, angles in `TRIG_MAX_ANGLE` units, 0 = 12 o'clock, clockwise).

Read what you need:
- `reference/pebble-api-reference.md`: graphics context, drawing primitives, bitmaps, fonts,
  text, paths, time, battery, connection, accelerometer.
- `reference/drawing-guide.md`: drawing techniques and colors.
- `reference/animation-patterns.md`: animation loops, easing and particles on Pebble.

The authoritative declarations are in the SDK's `pebble.h`
(`/root/.local/share/pebble-sdk/SDKs/current/sdk-core/pebble/emery/include/pebble.h`). Grep it for exact signatures.
