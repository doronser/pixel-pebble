#include "stage.h"

// The window, frame loop and services only exist on the watch. The host
// renderer (renderer/host.c) compiles this file with PBL_HOST_RENDER and
// drives the scene hooks directly, so only the helpers below are shared.
#ifndef PBL_HOST_RENDER

static Window *s_window;
static Layer *s_layer;
static AppTimer *s_timer;
static StageEvent s_event = StageEventLaunch;
static uint32_t s_t;
static uint32_t s_duration;
static bool s_playing;

// --- Frame loop --------------------------------------------------------------

static void play(StageEvent event, struct tm *now);

static void frame(void *data) {
  s_timer = NULL;
  s_t += STAGE_FRAME_MS / STAGE_SLOWMO > 0 ? STAGE_FRAME_MS / STAGE_SLOWMO : 1;
  if (s_t >= s_duration) {
    s_t = s_duration;
    s_playing = false;
#if STAGE_SLOWMO > 1
    // Test builds: loop minute events with a fake clock so the emulator's slow
    // screenshots can sample every part of the event.
    static int s_fake_minutes;
    time_t fake = time(NULL) + 60 * ++s_fake_minutes;
    layer_mark_dirty(s_layer);
    play(StageEventMinute, localtime(&fake));
    return;
#endif
  } else {
    s_timer = app_timer_register(STAGE_FRAME_MS, frame, NULL);
  }
  layer_mark_dirty(s_layer);
}

static void play(StageEvent event, struct tm *now) {
  if (s_timer) {
    app_timer_cancel(s_timer);
    s_timer = NULL;
  }
  s_event = event;
  scene_begin(event, now);
  s_duration = scene_event_duration(event);
  s_t = 0;
  s_playing = true;
  s_timer = app_timer_register(STAGE_FRAME_MS, frame, NULL);
  layer_mark_dirty(s_layer);
}

void stage_redraw(void) {
  if (s_layer) {
    layer_mark_dirty(s_layer);
  }
}

bool stage_is_playing(void) {
  return s_playing;
}

static void update_proc(Layer *layer, GContext *ctx) {
  scene_draw(ctx, layer_get_bounds(layer), s_t);
}

// --- Services ----------------------------------------------------------------

static void tick_handler(struct tm *tick_time, TimeUnits units_changed) {
  play(StageEventMinute, tick_time);
}

static void tap_handler(AccelAxisType axis, int32_t direction) {
  if (!s_playing) {
    time_t now = time(NULL);
    play(StageEventTap, localtime(&now));
  }
}

static void battery_handler(BatteryChargeState state) {
  scene_battery(state);
  stage_redraw();
}

static void bluetooth_handler(bool connected) {
  scene_bluetooth(connected);
  stage_redraw();
}

static void window_load(Window *window) {
  Layer *root = window_get_root_layer(window);
  s_layer = layer_create(layer_get_bounds(root));
  layer_set_update_proc(s_layer, update_proc);
  layer_add_child(root, s_layer);

  scene_load();
  scene_battery(battery_state_service_peek());
  scene_bluetooth(connection_service_peek_pebble_app_connection());

  time_t now = time(NULL);
  play(StageEventLaunch, localtime(&now));
}

static void window_unload(Window *window) {
  if (s_timer) {
    app_timer_cancel(s_timer);
    s_timer = NULL;
  }
  scene_unload();
  layer_destroy(s_layer);
  s_layer = NULL;
}

int main(void) {
  s_window = window_create();
  window_set_background_color(s_window, GColorBlack);
  window_set_window_handlers(s_window, (WindowHandlers) {
    .load = window_load,
    .unload = window_unload,
  });
  window_stack_push(s_window, false);

  tick_timer_service_subscribe(MINUTE_UNIT, tick_handler);
  accel_tap_service_subscribe(tap_handler);
  battery_state_service_subscribe(battery_handler);
  connection_service_subscribe((ConnectionHandlers) {
    .pebble_app_connection_handler = bluetooth_handler,
  });

  app_event_loop();

  connection_service_unsubscribe();
  battery_state_service_unsubscribe();
  accel_tap_service_unsubscribe();
  tick_timer_service_unsubscribe();
  window_destroy(s_window);
}

#endif  // PBL_HOST_RENDER

// --- Helpers -----------------------------------------------------------------

uint32_t fx_hash(uint32_t a, uint32_t b) {
  uint32_t h = a * 0x9E3779B1u ^ (b + 0x7F4A7C15u + (a << 6) + (a >> 2));
  h ^= h >> 15;
  h *= 0x2C1B3C6Du;
  h ^= h >> 12;
  return h;
}

int32_t fx_progress(uint32_t t, uint32_t start, uint32_t length) {
  if (t <= start) {
    return 0;
  }
  if (t >= start + length) {
    return 1000;
  }
  return (int32_t)((t - start) * 1000 / length);
}

int32_t fx_ease_out(int32_t p) {
  return 1000 - (1000 - p) * (1000 - p) / 1000;
}

int32_t fx_ease_in_out(int32_t p) {
  return p < 500 ? 2 * p * p / 1000 : 1000 - 2 * (1000 - p) * (1000 - p) / 1000;
}

int32_t fx_lerp(int32_t a, int32_t b, int32_t p) {
  return a + (b - a) * p / 1000;
}

int32_t fx_sin(int32_t amplitude, int32_t angle) {
  return amplitude * sin_lookup(angle) / TRIG_MAX_RATIO;
}

GColor fx_brighten(GColor c) {
  uint8_t r = c.r < 3 ? c.r + 1 : 3, g = c.g < 3 ? c.g + 1 : 3, b = c.b < 3 ? c.b + 1 : 3;
  return (GColor) { .argb = (uint8_t)((3 << 6) | (r << 4) | (g << 2) | b) };
}

GColor fx_darken(GColor c) {
  uint8_t r = c.r ? c.r - 1 : 0, g = c.g ? c.g - 1 : 0, b = c.b ? c.b - 1 : 0;
  return (GColor) { .argb = (uint8_t)((3 << 6) | (r << 4) | (g << 2) | b) };
}

bool fx_mask(const GBitmap *mask, int16_t x, int16_t y) {
  const GRect b = gbitmap_get_bounds(mask);
  if (x < 0 || y < 0 || x >= b.size.w || y >= b.size.h) {
    return false;
  }
  const uint8_t *data = gbitmap_get_data(mask);
  const uint16_t stride = gbitmap_get_bytes_per_row(mask);
  return (data[y * stride + x / 8] >> (x % 8)) & 1;
}

void fx_text_outlined(GContext *ctx, const char *text, GFont font, GRect box,
                      GTextAlignment align, GColor fill, GColor outline) {
  static const int8_t OFFSETS[8][2] = {{-2, 0}, {2, 0}, {0, -2}, {0, 2}, {-2, -2}, {2, -2}, {-2, 2}, {2, 2}};
  graphics_context_set_text_color(ctx, outline);
  for (int i = 0; i < 8; i++) {
    GRect r = box;
    r.origin.x += OFFSETS[i][0];
    r.origin.y += OFFSETS[i][1];
    graphics_draw_text(ctx, text, font, r, GTextOverflowModeFill, align, NULL);
  }
  graphics_context_set_text_color(ctx, fill);
  graphics_draw_text(ctx, text, font, box, GTextOverflowModeFill, align, NULL);
}

void fx_ellipse(GContext *ctx, GPoint center, int16_t rx, int16_t ry, GColor color) {
  graphics_context_set_fill_color(ctx, color);
  // Enough steps that dots touch on the larger radius.
  const int steps = rx > 4 ? rx * 2 : 8;
  for (int i = 0; i < steps; i++) {
    const int32_t a = TRIG_MAX_ANGLE * i / steps;
    const int16_t x = center.x + fx_sin(rx, a + TRIG_MAX_ANGLE / 4);
    const int16_t y = center.y + fx_sin(ry, a);
    graphics_fill_rect(ctx, GRect(x & ~1, y & ~1, 2, 2), 0, GCornerNone);
  }
}

typedef struct {
  const uint8_t *data;
  uint16_t stride;
  int16_t w, h;
} MaskView;

static MaskView mask_view(const GBitmap *mask) {
  const GRect b = gbitmap_get_bounds(mask);
  return (MaskView) { gbitmap_get_data(mask), gbitmap_get_bytes_per_row(mask), b.size.w, b.size.h };
}

static inline bool mask_at(const MaskView *m, int16_t x, int16_t y) {
  return x >= 0 && y >= 0 && x < m->w && y < m->h && ((m->data[y * m->stride + (x >> 3)] >> (x & 7)) & 1);
}

void fx_ripple(GBitmap *fb, GRect band, const GBitmap *mask, GRect always, const int8_t *dx) {
  const MaskView m = mask_view(mask);
  uint8_t row[256];
  const int16_t y_end = band.origin.y + band.size.h;
  const int16_t x_end = band.origin.x + band.size.w;
  for (int16_t y = band.origin.y; y < y_end; y++) {
    const int8_t d = dx[y - band.origin.y];
    if (d == 0) {
      continue;
    }
    GBitmapDataRowInfo info = gbitmap_get_data_row_info(fb, y);
    const bool row_in_always = y >= always.origin.y && y < always.origin.y + always.size.h;
    const int16_t n = info.max_x + 1 < 256 ? info.max_x + 1 : 256;
    memcpy(row, info.data, n);
    for (int16_t x = band.origin.x; x < x_end && x < n; x++) {
      const bool in = (row_in_always && x >= always.origin.x && x < always.origin.x + always.size.w) ||
                      mask_at(&m, x, y);
      const int16_t sx = x - d;
      if (in && sx >= info.min_x && sx < n) {
        info.data[x] = row[sx];
      }
    }
  }
}

void fx_shimmer(GBitmap *fb, GRect band, const GBitmap *mask, int32_t phase) {
  const MaskView m = mask_view(mask);
  const int16_t y_end = band.origin.y + band.size.h;
  const int16_t x_end = band.origin.x + band.size.w;
  for (int16_t y = band.origin.y & ~1; y < y_end; y += 2) {
    for (int16_t x = band.origin.x & ~1; x < x_end; x += 2) {
      const int32_t p = (x / 2 + (y / 2) * 3 + phase) % 23;
      if (p > 1 || !mask_at(&m, x, y)) {
        continue;
      }
      for (int16_t yy = y; yy < y + 2 && yy < y_end; yy++) {
        GBitmapDataRowInfo info = gbitmap_get_data_row_info(fb, yy);
        for (int16_t xx = x; xx < x + 2 && xx <= info.max_x; xx++) {
          GColor c = (GColor) { .argb = info.data[xx] };
          info.data[xx] = fx_brighten(p == 0 ? fx_brighten(c) : c).argb;
        }
      }
    }
  }
}

// 3x5 glyphs, row-major, top row in the high bits.
static uint16_t tiny_glyph(char c) {
  static const uint16_t DIGITS[10] = {
    0x7B6F, 0x2C97, 0x73E7, 0x72CF, 0x5BC9, 0x79CF, 0x79EF, 0x7292, 0x7BEF, 0x7BCF,
  };
  static const uint16_t LETTERS[26] = {
    0x2BED, 0x6BAE, 0x3923, 0x6B6E, 0x79A7, 0x79A4, 0x396B, 0x5BED, 0x7497, 0x126A,
    0x5BAD, 0x4927, 0x5FED, 0x6B6D, 0x2B6A, 0x6BA4, 0x2B73, 0x6BAD, 0x388E, 0x7492,
    0x5B6F, 0x5B6A, 0x5BFD, 0x5AAD, 0x5A92, 0x72A7,
  };
  if (c >= '0' && c <= '9') return DIGITS[c - '0'];
  if (c >= 'A' && c <= 'Z') return LETTERS[c - 'A'];
  if (c == ':') return 0x0410;
  return 0;
}

int16_t fx_tiny_text_width(const char *text, int16_t scale) {
  const int16_t n = strlen(text);
  return n ? (n * 4 - 1) * scale : 0;
}

int16_t fx_tiny_text(GContext *ctx, const char *text, GPoint origin, int16_t scale, GColor color) {
  graphics_context_set_fill_color(ctx, color);
  int16_t x = origin.x;
  for (const char *c = text; *c; c++) {
    const uint16_t g = tiny_glyph(*c);
    for (int row = 0; row < 5; row++) {
      for (int col = 0; col < 3; col++) {
        if (g & (1 << (14 - row * 3 - col))) {
          graphics_fill_rect(ctx, GRect(x + col * scale, origin.y + row * scale, scale, scale), 0, GCornerNone);
        }
      }
    }
    x += 4 * scale;
  }
  return x - origin.x - scale;
}
