#pragma once
#include <pebble.h>

// Stage: a tiny engine for "living scene" watchfaces.
//
// The engine owns the window, the services (time, tap, battery, bluetooth) and
// a short frame loop. A scene (scene.c) only implements the hooks below and
// draws the whole screen for a given time t into its event. Every minute the
// engine plays one event of scene_event_duration() ms — this is where the time
// change happens — then stops and leaves the final frame on screen, so the
// watch sleeps between minutes.

#define STAGE_FRAME_MS 50  // 20 fps while an event plays

// Test builds can stretch time so emulator screenshots (~1/s) can sample an
// event: build with -DSTAGE_SLOWMO=10.
#ifndef STAGE_SLOWMO
#define STAGE_SLOWMO 1
#endif

typedef enum {
  StageEventMinute,   // the minute changed: animate the old time into the new one
  StageEventTap,      // wrist flick: play for fun, time is unchanged
  StageEventLaunch,   // watchface just opened
} StageEvent;

// --- Hooks implemented by the scene ------------------------------------------
void scene_load(void);
void scene_unload(void);
// Called before an event plays. For StageEventMinute, `now` holds the new time;
// the scene keeps the previous one to animate from.
void scene_begin(StageEvent event, struct tm *now);
uint32_t scene_event_duration(StageEvent event);
// Draw the full screen. t runs 0..duration while playing; when idle the engine
// redraws with t == duration.
void scene_draw(GContext *ctx, GRect bounds, uint32_t t);
void scene_battery(BatteryChargeState state);
void scene_bluetooth(bool connected);

// --- Engine ------------------------------------------------------------------
void stage_redraw(void);
bool stage_is_playing(void);

// --- Helpers for scenes ------------------------------------------------------

// Deterministic hash noise: same inputs give the same value every frame.
uint32_t fx_hash(uint32_t a, uint32_t b);

// 0..1000 progress of t within [start, start + length], clamped.
int32_t fx_progress(uint32_t t, uint32_t start, uint32_t length);
int32_t fx_ease_out(int32_t p);    // p: 0..1000
int32_t fx_ease_in_out(int32_t p); // p: 0..1000
int32_t fx_lerp(int32_t a, int32_t b, int32_t p);  // p: 0..1000
int32_t fx_sin(int32_t amplitude, int32_t angle);  // angle in TRIG_MAX_ANGLE units

// One palette step brighter/darker on each channel (Pebble colors are 2-bit/channel).
GColor fx_brighten(GColor c);
GColor fx_darken(GColor c);

// Read a pixel of a 1-bit mask resource (false outside its bounds).
bool fx_mask(const GBitmap *mask, int16_t x, int16_t y);

// Text with a 2px outline, drawn on the 2x pixel grid the art uses.
void fx_text_outlined(GContext *ctx, const char *text, GFont font, GRect box,
                      GTextAlignment align, GColor fill, GColor outline);

// Tiny 3x5 pixel font (0-9, A-Z, space, colon) drawn at `scale` px per font
// pixel. Crisp at small sizes, where Pebble's TTF rendering smears pixel fonts.
// Returns the drawn width.
int16_t fx_tiny_text(GContext *ctx, const char *text, GPoint origin, int16_t scale, GColor color);
int16_t fx_tiny_text_width(const char *text, int16_t scale);

// Dotted ellipse (2x2 dots), e.g. water rings.
void fx_ellipse(GContext *ctx, GPoint center, int16_t rx, int16_t ry, GColor color);

// Framebuffer effects. Call between graphics_capture_frame_buffer() and
// graphics_release_frame_buffer(); no other drawing is allowed in between.
//
// Shift each row of `band` horizontally by dx[row - band.origin.y] pixels, only
// for pixels inside `mask` or inside `always` (e.g. the time text box).
void fx_ripple(GBitmap *fb, GRect band, const GBitmap *mask, GRect always, const int8_t *dx);
// Glints: brighten a moving diagonal pattern of 2x2 blocks inside `mask`.
void fx_shimmer(GBitmap *fb, GRect band, const GBitmap *mask, int32_t phase);
