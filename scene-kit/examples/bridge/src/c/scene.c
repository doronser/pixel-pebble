// Scene: "The Bridge" — a couple on a garden bridge over a koi stream.
//
// Diegetic UI: the time is a reflection in the stream, the date is carved into
// the bridge, the three lanterns are the battery, and a broken heart over the
// couple means the phone is disconnected.
//
// Minute event: a koi leaps out of the stream, arcs over the time and splashes
// down; the splash ripples scramble the old time, and the new time surfaces as
// the water settles. Fireflies drift and the lanterns flicker throughout.
#include "stage.h"

// Layout (screen is 200x228; art is on a 2x pixel grid).
#define WATER_TOP 140
#define TIME_Y 186
#define TIME_H 34
#define DATE_Y 121
static const GPoint LANTERNS[3] = {{143, 61}, {165, 64}, {188, 62}};
static const GPoint HEART = {104, 36};

// Event timeline (ms).
#define T_LEAP 300          // koi leaves the water
#define T_SPLASH 1100       // koi lands
#define T_SWAP 1300         // old time -> new time, hidden by the splash
#define T_SETTLE 2900       // ripples gone
#define EVENT_MS 3400
#define LAUNCH_MS 3400

#define KOI_FROM_X 36
#define KOI_TO_X 158
#define KOI_WATER_Y 204
#define KOI_ARC_H 70

#define NUM_FIREFLIES 7
static const GPoint FIREFLY_HOME[NUM_FIREFLIES] = {
  {22, 34}, {62, 16}, {176, 28}, {30, 104}, {184, 112}, {150, 92}, {12, 150},
};

static GBitmap *s_bg;
static GBitmap *s_mask;
static GBitmap *s_koi_sheet;
static GBitmap *s_koi[3];  // rising, level, diving
static GFont s_time_font;

static char s_old_time[8];
static char s_new_time[8];
static char s_date[12];
static StageEvent s_event;
static BatteryChargeState s_battery;
static bool s_connected = true;

// --- Hooks -------------------------------------------------------------------

void scene_load(void) {
  s_bg = gbitmap_create_with_resource(RESOURCE_ID_BG);
  s_mask = gbitmap_create_with_resource(RESOURCE_ID_WATER_MASK);
  s_koi_sheet = gbitmap_create_with_resource(RESOURCE_ID_KOI);
  for (int i = 0; i < 3; i++) {
    s_koi[i] = gbitmap_create_as_sub_bitmap(s_koi_sheet, GRect(i * 28, 0, 28, 28));
  }
  s_time_font = fonts_load_custom_font(resource_get_handle(RESOURCE_ID_FONT_TIME_32));
}

void scene_unload(void) {
  for (int i = 0; i < 3; i++) {
    gbitmap_destroy(s_koi[i]);
  }
  gbitmap_destroy(s_koi_sheet);
  gbitmap_destroy(s_mask);
  gbitmap_destroy(s_bg);
  fonts_unload_custom_font(s_time_font);
}

static void format_time(char *buf, size_t size, struct tm *now) {
  strftime(buf, size, clock_is_24h_style() ? "%H:%M" : "%I:%M", now);
  if (!clock_is_24h_style() && buf[0] == '0') {
    memmove(buf, buf + 1, size - 1);
  }
}

void scene_begin(StageEvent event, struct tm *now) {
  s_event = event;
  char fresh[8];
  format_time(fresh, sizeof(fresh), now);
  // Launch has no "previous" time; tap replays with the same time on both sides.
  strncpy(s_old_time, event == StageEventMinute && s_new_time[0] ? s_new_time : fresh, sizeof(s_old_time));
  strncpy(s_new_time, fresh, sizeof(s_new_time));

  strftime(s_date, sizeof(s_date), "%a %d", now);
  for (char *c = s_date; *c; c++) {
    if (*c >= 'a' && *c <= 'z') {
      *c -= 'a' - 'A';
    }
  }
}

uint32_t scene_event_duration(StageEvent event) {
  return event == StageEventLaunch ? LAUNCH_MS : EVENT_MS;
}

void scene_battery(BatteryChargeState state) {
  s_battery = state;
}

void scene_bluetooth(bool connected) {
  s_connected = connected;
}

// --- Pieces ------------------------------------------------------------------

static GPoint koi_position(uint32_t t, int *pose) {
  const int32_t p = fx_progress(t, T_LEAP, T_SPLASH - T_LEAP);
  *pose = p < 380 ? 0 : p < 620 ? 1 : 2;
  const int16_t x = fx_lerp(KOI_FROM_X, KOI_TO_X, p);
  const int16_t y = KOI_WATER_Y - KOI_ARC_H * 4 * p / 1000 * (1000 - p) / 1000;
  return GPoint(x, y);
}

// Water displacement per row: a small wave from the leap, a big one from the
// splash, both decaying.
static void ripple_rows(uint32_t t, int8_t *dx, int16_t rows) {
  int32_t amp = 0;  // in 1/10 px
  if (t >= T_LEAP && t < T_SPLASH) {
    amp = 20 * (1000 - fx_progress(t, T_LEAP, T_SPLASH - T_LEAP)) / 1000;
  } else if (t >= T_SPLASH && t < T_SETTLE) {
    amp = 70 * (1000 - fx_ease_out(fx_progress(t, T_SPLASH, T_SETTLE - T_SPLASH))) / 1000;
  }
  // At rest, a faint fixed wobble keeps the time looking reflected, not printed.
  if (amp == 0) {
    for (int16_t i = 0; i < rows; i++) {
      dx[i] = ((i / 2) % 6 == 5) ? 2 : 0;
    }
    return;
  }
  for (int16_t i = 0; i < rows; i++) {
    const int32_t angle = (i * TRIG_MAX_ANGLE / 14) - (int32_t)t * (TRIG_MAX_ANGLE / 400);
    // Snap to the 2x grid so the art doesn't tear into half-pixels.
    dx[i] = (fx_sin(amp, angle) / 10) & ~1;
  }
}

static void draw_rings(GContext *ctx, uint32_t t, uint32_t start, GPoint c, uint32_t length) {
  if (t < start || t >= start + length) {
    return;
  }
  const int32_t p = fx_progress(t, start, length);
  static const uint8_t RING_COLORS[] = {GColorWhiteARGB8, GColorCelesteARGB8, GColorPictonBlueARGB8,
                                        GColorVividCeruleanARGB8};
  for (int ring = 0; ring < 2; ring++) {
    const int32_t rp = p - ring * 250;
    if (rp <= 0) {
      continue;
    }
    const int16_t rx = 4 + 56 * fx_ease_out(rp) / 1000;
    const GColor color = (GColor) { .argb = RING_COLORS[rp * 4 / 1001] };
    fx_ellipse(ctx, c, rx, rx / 4 + 1, color);
  }
}

static void draw_splash(GContext *ctx, uint32_t t, uint32_t start, GPoint c) {
  const uint32_t length = 650;
  if (t < start || t >= start + length) {
    return;
  }
  const int32_t e = t - start;  // ms
  for (int i = 0; i < 8; i++) {
    const int32_t vx = (int32_t)(fx_hash(i, start) % 70) - 35;   // px/s
    const int32_t vy = 90 + (int32_t)(fx_hash(i + 17, start) % 90);
    const int16_t x = c.x + vx * e / 1000;
    const int16_t y = c.y - vy * e / 1000 + 260 * e / 1000 * e / 1000;
    if (y > c.y + 2) {
      continue;
    }
    graphics_context_set_fill_color(ctx, i % 3 ? GColorCeleste : GColorWhite);
    graphics_fill_rect(ctx, GRect(x & ~1, y & ~1, 2, 2), 0, GCornerNone);
  }
}

// Digits that change sink (darken) into the splash and the new ones surface
// (brighten) one by one; digits that stay the same only ripple with the water.
static void draw_time(GContext *ctx, GRect bounds, uint32_t t) {
  static const uint8_t DEPTH[] = {GColorOxfordBlueARGB8, GColorCobaltBlueARGB8, GColorVividCeruleanARGB8,
                                  GColorPictonBlueARGB8, GColorCelesteARGB8};
  const int len = strlen(s_new_time);
  const int16_t char_w = 32;
  const int16_t x0 = (bounds.size.w - len * char_w) / 2;
  const bool launch = s_event == StageEventLaunch;

  for (int i = 0; i < len; i++) {
    const bool changed = launch || (s_event == StageEventMinute && (int)strlen(s_old_time) == len &&
                                    s_old_time[i] != s_new_time[i]) ||
                         (s_event == StageEventMinute && (int)strlen(s_old_time) != len);
    char ch[2] = {s_new_time[i], 0};
    int level = 4;
    if (changed) {
      if (t < T_SWAP && !launch) {
        ch[0] = (int)strlen(s_old_time) == len ? s_old_time[i] : ' ';
        level = 4 - fx_progress(t, T_SPLASH, T_SWAP - T_SPLASH) * 4 / 1000;
      } else {
        // Surface in turn, left to right among the changed digits.
        level = fx_progress(t, (launch ? 200 : T_SWAP) + i * 140, 700) * 4 / 1000;
      }
    }
    if (ch[0] == ' ') {
      continue;
    }
    fx_text_outlined(ctx, ch, s_time_font, GRect(x0 + i * char_w, TIME_Y, char_w, TIME_H), GTextAlignmentCenter,
                     (GColor) { .argb = DEPTH[level] }, level >= 2 ? GColorOxfordBlue : (GColor) { .argb = DEPTH[level] });
  }
}

static void draw_lanterns(GContext *ctx, uint32_t t) {
  const int pct = s_battery.charge_percent;
  int lit = pct > 66 ? 3 : pct > 33 ? 2 : pct > 10 ? 1 : 0;
  if (s_battery.is_charging && stage_is_playing()) {
    lit = (t / 350) % 4;  // lanterns light up in turn while charging
  }
  for (int i = 0; i < 3; i++) {
    const GPoint c = LANTERNS[i];
    if (i >= lit) {
      // Snuffed: paint the lantern body dark.
      graphics_context_set_fill_color(ctx, GColorDarkGray);
      graphics_fill_rect(ctx, GRect(c.x - 3, c.y - 3, 6, 8), 0, GCornerNone);
      graphics_context_set_fill_color(ctx, GColorBlack);
      graphics_fill_rect(ctx, GRect(c.x - 1, c.y - 1, 2, 4), 0, GCornerNone);
      continue;
    }
    const bool flick = stage_is_playing() && (fx_hash(t / 100, i) % 5 == 0);
    graphics_context_set_fill_color(ctx, flick ? GColorOrange : GColorChromeYellow);
    graphics_fill_rect(ctx, GRect(c.x - 2, c.y - 2, 4, 6), 0, GCornerNone);
    graphics_context_set_fill_color(ctx, flick ? GColorChromeYellow : GColorPastelYellow);
    graphics_fill_rect(ctx, GRect(c.x - 1, c.y, 2, 2), 0, GCornerNone);
    // Glow dots around the lantern.
    graphics_context_set_fill_color(ctx, GColorRajah);
    graphics_fill_rect(ctx, GRect(c.x - 5, c.y, 2, 2), 0, GCornerNone);
    graphics_fill_rect(ctx, GRect(c.x + 3, c.y, 2, 2), 0, GCornerNone);
    if (!flick) {
      graphics_fill_rect(ctx, GRect(c.x - 1, c.y + 5, 2, 2), 0, GCornerNone);
    }
  }
}

static void draw_fireflies(GContext *ctx, uint32_t t) {
  for (int i = 0; i < NUM_FIREFLIES; i++) {
    const int32_t phase = fx_hash(i, 99) % TRIG_MAX_ANGLE;
    const int16_t x = FIREFLY_HOME[i].x + fx_sin(8, phase + (int32_t)t * (TRIG_MAX_ANGLE / (2600 + i * 300)));
    const int16_t y = FIREFLY_HOME[i].y + fx_sin(5, phase * 3 + (int32_t)t * (TRIG_MAX_ANGLE / (1900 + i * 250)));
    const bool glow = ((t / 180) + i * 3) % 6 != 0;
    const int16_t fx = x & ~1, fy = y & ~1;
    if (glow) {
      graphics_context_set_fill_color(ctx, GColorSpringBud);
      graphics_fill_rect(ctx, GRect(fx - 2, fy, 6, 2), 0, GCornerNone);
      graphics_fill_rect(ctx, GRect(fx, fy - 2, 2, 6), 0, GCornerNone);
    }
    graphics_context_set_fill_color(ctx, glow ? GColorWhite : GColorSpringBud);
    graphics_fill_rect(ctx, GRect(fx, fy, 2, 2), 0, GCornerNone);
  }
}

static void draw_broken_heart(GContext *ctx, uint32_t t) {
  static const char *HEART_ROWS[] = {
    ".RR.RR.",
    "RRRKRRR",
    "RRKRRRR",
    ".RRKRR.",
    "..RKR..",
    "...R...",
  };
  const int16_t bob = stage_is_playing() ? fx_sin(2, (int32_t)t * (TRIG_MAX_ANGLE / 900)) & ~1 : 0;
  for (int y = 0; y < 6; y++) {
    for (int x = 0; x < 7; x++) {
      const char ch = HEART_ROWS[y][x];
      if (ch == '.') {
        continue;
      }
      graphics_context_set_fill_color(ctx, ch == 'R' ? GColorRed : GColorBlack);
      graphics_fill_rect(ctx, GRect(HEART.x - 7 + x * 2, HEART.y + bob + y * 2, 2, 2), 0, GCornerNone);
    }
  }
}

// --- Frame -------------------------------------------------------------------

void scene_draw(GContext *ctx, GRect bounds, uint32_t t) {
  graphics_context_set_compositing_mode(ctx, GCompOpAssign);
  graphics_draw_bitmap_in_rect(ctx, s_bg, bounds);

  draw_time(ctx, bounds, t);

  // Water: ripple (including the reflected time) and glints.
  const GRect water = GRect(0, WATER_TOP, bounds.size.w, bounds.size.h - WATER_TOP);
  int8_t dx[100];
  ripple_rows(t, dx, water.size.h);
  GBitmap *fb = graphics_capture_frame_buffer(ctx);
  if (fb) {
    fx_ripple(fb, water, s_mask, GRect(0, TIME_Y - 4, bounds.size.w, TIME_H + 8), dx);
    fx_shimmer(fb, water, s_mask, (int32_t)t / 90);
    graphics_release_frame_buffer(ctx, fb);
  }

  const GPoint takeoff = GPoint(KOI_FROM_X, KOI_WATER_Y);
  const GPoint landing = GPoint(KOI_TO_X, KOI_WATER_Y);
  if (s_event != StageEventLaunch) {
    draw_rings(ctx, t, T_LEAP, takeoff, 900);
    draw_rings(ctx, t, T_SPLASH, landing, 1600);
    draw_splash(ctx, t, T_LEAP, takeoff);
    draw_splash(ctx, t, T_SPLASH, landing);
    if (t >= T_LEAP && t < T_SPLASH) {
      int pose;
      const GPoint k = koi_position(t, &pose);
      graphics_context_set_compositing_mode(ctx, GCompOpSet);
      graphics_draw_bitmap_in_rect(ctx, s_koi[pose], GRect((k.x - 14) & ~1, (k.y - 14) & ~1, 28, 28));
      graphics_context_set_compositing_mode(ctx, GCompOpAssign);
    }
  }

  draw_lanterns(ctx, t);
  if (s_connected) {
    draw_fireflies(ctx, t);
  } else {
    draw_broken_heart(ctx, t);
  }

  // Date carved into the bridge's underside.
  const int16_t dw = fx_tiny_text_width(s_date, 2);
  fx_tiny_text(ctx, s_date, GPoint((110 - dw / 2) & ~1, DATE_Y - 1), 2, GColorRajah);
}
