// Scene: "Bone Bat Neon" — a Halloween couple under a neon horse, next to a
// warm-lit saloon, holding a skeleton-bat prop.
//
// Diegetic UI: the time is a pink neon sign in the night sky, the date is on a
// small wooden sign hanging from the saloon balcony, the saloon's three lit
// windows are the battery, and the neon horse goes dark ("unplugged") when the
// phone disconnects.
//
// Minute event: the skeleton bat comes alive, swoops up from the saloon and
// flies along the sign, biting the old digits that change out of their sockets
// and carrying them off into the night. The bare glass tubes of the new digits
// are left behind and sputter to life with sparks. Glints run along the neon
// horse, the jack-o'-lantern flickers and throws embers, the windows flicker.
#include "stage.h"

// Layout (screen is 200x228; art is on a 2x pixel grid).
#define TIME_Y 6
#define TIME_H 36
#define DIGIT_ADV 30
#define COLON_ADV 14
#define TIME_CY 22          // vertical centre of the digits' ink
static const GPoint LANTERN = {88, 52};
static const GRect SIGN = {{140, 48}, {56, 16}};

// Saloon windows (battery), in the order they light up.
#define NUM_WINDOWS 3
static const GRect WINDOWS[NUM_WINDOWS] = {
  {{156, 96}, {30, 54}},  // ground floor, left panes
  {{186, 96}, {14, 54}},  // ground floor, right panes
  {{156, 66}, {44, 28}},  // upstairs
};

// Event timeline (ms).
#define T_BUZZ 300          // changed digits buzz until the bat arrives
#define T_BAT0 300          // bat enters at the right
#define T_BAT1 2100         // bat leaves at the top left
#define IGNITE_DELAY 350    // socket stays dark this long after a bite
#define IGNITE_MS 450       // flicker-on length
#define SPARK_MS 800
#define EVENT_MS 3200
#define LAUNCH_MS 3000

#define BAT_X0 236
#define BAT_X1 (-48)
#define BAT_LOW_X 100       // lowest point of the swoop (digit height)
#define BAT_W 48
#define BAT_H 22

#define MAX_CHARS 6

static GBitmap *s_bg;
static GBitmap *s_neon_mask;
static GBitmap *s_window_mask;
static GBitmap *s_bat_sheet;
static GBitmap *s_bat[3];  // wings up, level, down
static GFont s_time_font;

static char s_old_time[8];
static char s_new_time[8];
static bool s_changed[MAX_CHARS];  // per slot of the new time
static char s_date[12];
static StageEvent s_event;
static BatteryChargeState s_battery;
static bool s_connected = true;

// --- Hooks -------------------------------------------------------------------

void scene_load(void) {
  s_bg = gbitmap_create_with_resource(RESOURCE_ID_BG);
  s_neon_mask = gbitmap_create_with_resource(RESOURCE_ID_NEON_MASK);
  s_window_mask = gbitmap_create_with_resource(RESOURCE_ID_WINDOW_MASK);
  s_bat_sheet = gbitmap_create_with_resource(RESOURCE_ID_BAT);
  for (int i = 0; i < 3; i++) {
    s_bat[i] = gbitmap_create_as_sub_bitmap(s_bat_sheet, GRect(i * BAT_W, 0, BAT_W, BAT_H));
  }
  s_time_font = fonts_load_custom_font(resource_get_handle(RESOURCE_ID_FONT_TIME_32));
}

void scene_unload(void) {
  for (int i = 0; i < 3; i++) {
    gbitmap_destroy(s_bat[i]);
  }
  gbitmap_destroy(s_bat_sheet);
  gbitmap_destroy(s_window_mask);
  gbitmap_destroy(s_neon_mask);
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
  strncpy(s_old_time, event == StageEventMinute && s_new_time[0] ? s_new_time : fresh, sizeof(s_old_time));
  strncpy(s_new_time, fresh, sizeof(s_new_time));

  const int len = strlen(s_new_time);
  const bool same_len = (int)strlen(s_old_time) == len;
  for (int i = 0; i < MAX_CHARS; i++) {
    s_changed[i] = i < len && (event == StageEventLaunch ||
                               (event == StageEventMinute && (!same_len || s_old_time[i] != s_new_time[i])));
  }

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

// --- Time layout ---------------------------------------------------------------

static int16_t char_adv(char c) {
  return c == ':' ? COLON_ADV : DIGIT_ADV;
}

// Centre x of each glyph of `s`, the whole string centred on the screen.
static int layout(const char *s, int16_t *cx) {
  const int len = strlen(s);
  int16_t w = 0;
  for (int i = 0; i < len; i++) {
    w += char_adv(s[i]);
  }
  int16_t x = 100 - w / 2;
  for (int i = 0; i < len; i++) {
    cx[i] = x + char_adv(s[i]) / 2;
    x += char_adv(s[i]);
  }
  return len;
}

static void draw_glyph(GContext *ctx, char c, int16_t cx, int16_t top, GColor fill, GColor outline) {
  const char s[2] = {c, 0};
  fx_text_outlined(ctx, s, s_time_font, GRect((cx - 16) & ~1, top & ~1, 32, TIME_H), GTextAlignmentCenter, fill,
                   outline);
}

// --- Bat -----------------------------------------------------------------------

static bool bat_flies(void) {
  return s_event != StageEventLaunch;
}

// Bat centre at time t: a swoop from the saloon up to the sign, along it, and
// out over the horse's head.
static GPoint bat_pos(int32_t t) {
  const int32_t p = fx_progress(t < 0 ? 0 : t, T_BAT0, T_BAT1 - T_BAT0);
  const int32_t x = fx_lerp(BAT_X0, BAT_X1, p);
  const int32_t d = x - BAT_LOW_X;
  int32_t y = TIME_CY + 2;
  if (d > 0) {
    y += d * d * 64 / (136 * 136);
  } else {
    y -= d * d * 76 / (148 * 148);
  }
  return GPoint(x, y);
}

// When the bat's mouth passes glyph centre `cx`.
static int32_t bite_time(int16_t cx) {
  return T_BAT0 + (int32_t)(BAT_X0 - cx) * (T_BAT1 - T_BAT0) / (BAT_X0 - BAT_X1);
}

static void draw_bat(GContext *ctx, uint32_t t) {
  if (!bat_flies() || t < T_BAT0 || t >= T_BAT1) {
    return;
  }
  static const uint8_t CYCLE[4] = {0, 1, 2, 1};
  const GPoint b = bat_pos(t);
  graphics_context_set_compositing_mode(ctx, GCompOpSet);
  graphics_draw_bitmap_in_rect(ctx, s_bat[CYCLE[(t / 70) % 4]],
                               GRect((b.x - BAT_W / 2) & ~1, (b.y - BAT_H / 2) & ~1, BAT_W, BAT_H));
  graphics_context_set_compositing_mode(ctx, GCompOpAssign);
}

// --- Sparks --------------------------------------------------------------------

static void draw_sparks(GContext *ctx, uint32_t t, int32_t start, GPoint c, int n, uint32_t seed) {
  if ((int32_t)t < start || (int32_t)t >= start + SPARK_MS) {
    return;
  }
  const int32_t e = t - start;
  static const uint8_t COLORS[] = {GColorWhiteARGB8, GColorPastelYellowARGB8, GColorChromeYellowARGB8,
                                   GColorOrangeARGB8, GColorRedARGB8};
  for (int i = 0; i < n; i++) {
    const int32_t vx = (int32_t)(fx_hash(i, seed) % 140) - 70;  // px/s
    const int32_t vy = -40 - (int32_t)(fx_hash(i + 31, seed) % 90);
    const int16_t x = c.x + vx * e / 1000;
    const int16_t y = c.y + vy * e / 1000 + 300 * e / 1000 * e / 1000;
    const int life = (e * 5 / SPARK_MS + (i & 1)) % 5;
    graphics_context_set_fill_color(ctx, (GColor) { .argb = COLORS[life] });
    graphics_fill_rect(ctx, GRect(x & ~1, y & ~1, 2, 2), 0, GCornerNone);
  }
}

// --- Neon sign -----------------------------------------------------------------

#define NEON_FILL GColorRichBrilliantLavender
#define NEON_GLOW GColorPurple
#define TUBE_FILL GColorImperialPurple

static void draw_lit(GContext *ctx, char c, int16_t cx, int16_t top) {
  draw_glyph(ctx, c, cx, top, NEON_FILL, NEON_GLOW);
}

static void draw_tube(GContext *ctx, char c, int16_t cx, int16_t top) {
  draw_glyph(ctx, c, cx, top, TUBE_FILL, GColorBlack);
}

// Draws a changed new digit in its socket: dark glass until it ignites, then a
// flicker (with a white flash on the first strike) into steady neon.
static void draw_igniting(GContext *ctx, char c, int16_t cx, uint32_t t, int32_t ignite) {
  const int32_t e = (int32_t)t - ignite;
  if (e < 0) {
    draw_tube(ctx, c, cx, TIME_Y);
    return;
  }
  if (e >= IGNITE_MS) {
    draw_lit(ctx, c, cx, TIME_Y);
    return;
  }
  // on, off, on, on, off, on, on, on, off
  static const bool PATTERN[9] = {true, false, true, true, false, true, true, true, false};
  const int f = e * 9 / IGNITE_MS;
  if (!PATTERN[f]) {
    draw_tube(ctx, c, cx, TIME_Y);
  } else if (f == 0) {
    draw_glyph(ctx, c, cx, TIME_Y, GColorWhite, GColorShockingPink);
  } else {
    draw_lit(ctx, c, cx, TIME_Y);
  }
}

// Unchanged digits wobble when a wing brushes them.
static int16_t brush_wobble(int16_t cx, uint32_t t) {
  if (!bat_flies() || t < T_BAT0 || t >= T_BAT1) {
    return 0;
  }
  const int32_t d = bat_pos(t).x - cx;
  if (d < -26 || d > 26) {
    return 0;
  }
  return (t / 50) % 2 ? 2 : -2;
}

static void draw_time(GContext *ctx, uint32_t t) {
  int16_t ncx[MAX_CHARS], ocx[MAX_CHARS];
  const int nlen = layout(s_new_time, ncx);
  // The sign hangs from two wires.
  graphics_context_set_fill_color(ctx, GColorDarkGray);
  graphics_fill_rect(ctx, GRect((ncx[0] - 2) & ~1, 0, 2, TIME_Y + 4), 0, GCornerNone);
  graphics_fill_rect(ctx, GRect((ncx[nlen - 1]) & ~1, 0, 2, TIME_Y + 4), 0, GCornerNone);
  const int olen = layout(s_old_time, ocx);
  const bool minute = s_event == StageEventMinute;

  // New time: unchanged glyphs lit, changed ones in their sockets.
  for (int i = 0; i < nlen; i++) {
    if (!s_changed[i]) {
      draw_lit(ctx, s_new_time[i], ncx[i], TIME_Y + brush_wobble(ncx[i], t));
    } else if (s_event == StageEventLaunch) {
      draw_igniting(ctx, s_new_time[i], ncx[i], t, 300 + i * 200);
    } else if ((int32_t)t >= bite_time(ncx[i])) {
      draw_igniting(ctx, s_new_time[i], ncx[i], t, bite_time(ncx[i]) + IGNITE_DELAY);
    }
  }
  if (!minute) {
    return;
  }

  // Old glyphs that change: buzz, get bitten, then dangle from the bat in a
  // chain (first bitten hangs closest).
  int chain = 0;
  for (int i = olen - 1; i >= 0; i--) {
    const bool changed = olen != nlen || s_changed[i];
    if (!changed) {
      continue;
    }
    const int32_t bite = bite_time(ocx[i]);
    if ((int32_t)t < bite) {
      int16_t jx = 0;
      bool dim = false;
      if (t < T_BUZZ + 300 || (int32_t)t > bite - 200) {
        jx = (fx_hash(t / 50, i) % 3 == 0) ? 2 : 0;
        dim = fx_hash(t / 50, i + 7) % 4 == 0;
      }
      if ((int32_t)t > bite - 60) {
        // The bite: a white flash as the tube cracks.
        draw_glyph(ctx, s_old_time[i], ocx[i], TIME_Y, GColorWhite, GColorShockingPink);
      } else if (dim) {
        draw_tube(ctx, s_old_time[i], ocx[i] + jx, TIME_Y);
      } else {
        draw_lit(ctx, s_old_time[i], ocx[i] + jx, TIME_Y);
      }
    } else if ((int32_t)t < T_BAT1 + 400) {
      // Hang below the bat, following its path a little behind.
      const int32_t lag = 60 + chain * 190;
      const GPoint b = bat_pos((int32_t)t - lag);
      const int32_t grip = fx_ease_out(fx_progress(t, bite, 220));
      const int16_t swing = fx_sin(4, ((int32_t)t - bite) * (TRIG_MAX_ANGLE / 500));
      const int16_t x = fx_lerp(ocx[i], b.x + swing, grip);
      const int16_t top = fx_lerp(TIME_Y, b.y + 2 + chain * 6, grip);
      // Ripped out of its socket, the tube sputters and goes dark.
      const int32_t since = (int32_t)t - bite;
      if (since < 250 || (since < 450 && (since / 50) % 2)) {
        draw_lit(ctx, s_old_time[i], x, top);
      } else {
        draw_glyph(ctx, s_old_time[i], x, top, GColorPurple, GColorBlack);
      }
    }
    chain++;
  }
}

static void draw_time_sparks(GContext *ctx, uint32_t t) {
  int16_t ncx[MAX_CHARS];
  const int nlen = layout(s_new_time, ncx);
  for (int i = 0; i < nlen; i++) {
    if (!s_changed[i]) {
      continue;
    }
    const int32_t ignite = s_event == StageEventLaunch ? 300 + i * 200 : bite_time(ncx[i]) + IGNITE_DELAY;
    if (s_event == StageEventMinute) {
      // The socket spits sparks where the old digit was ripped out.
      draw_sparks(ctx, t, bite_time(ncx[i]), GPoint(ncx[i], TIME_CY + 8), 6, i + 11);
    }
    draw_sparks(ctx, t, ignite, GPoint(ncx[i], TIME_CY), 5, i + 23);
  }
}

// --- Scenery -------------------------------------------------------------------

static int windows_lit(uint32_t t, bool *warming) {
  const int pct = s_battery.charge_percent;
  int lit = pct > 66 ? 3 : pct > 33 ? 2 : pct > 10 ? 1 : 0;
  *warming = false;
  if (s_battery.is_charging) {
    if (stage_is_playing()) {
      lit = (t / 400) % 4;  // windows light up in turn while charging
    } else if (lit < NUM_WINDOWS) {
      *warming = true;      // the next window glows dimly
    }
  }
  return lit;
}

static void recolor(GBitmap *fb, const GBitmap *mask, GRect r, int darken, bool brighten) {
  for (int16_t y = r.origin.y; y < r.origin.y + r.size.h; y++) {
    GBitmapDataRowInfo info = gbitmap_get_data_row_info(fb, y);
    for (int16_t x = r.origin.x; x < r.origin.x + r.size.w && x <= info.max_x; x++) {
      if (!fx_mask(mask, x, y)) {
        continue;
      }
      GColor c = (GColor) { .argb = info.data[x] };
      for (int k = 0; k < darken; k++) {
        c = fx_darken(c);
      }
      if (brighten) {
        c = fx_brighten(c);
      }
      info.data[x] = c.argb;
    }
  }
}

static void draw_windows(GBitmap *fb, uint32_t t) {
  bool warming;
  const int lit = windows_lit(t, &warming);
  for (int i = 0; i < NUM_WINDOWS; i++) {
    if (i < lit) {
      // Candle flicker: a lit pane brightens for a frame now and then.
      // The upstairs panes are dim in the art; light them up properly.
      const bool flick = stage_is_playing() && fx_hash(t / 100, i + 40) % 9 == 0;
      if (flick || i == 2) {
        recolor(fb, s_window_mask, WINDOWS[i], 0, true);
      }
    } else {
      recolor(fb, s_window_mask, WINDOWS[i], (warming && i == lit) ? 1 : 2, false);
    }
  }
}

static void draw_neon_horse(GBitmap *fb, uint32_t t) {
  const GRect horse = GRect(0, 30, 92, 150);
  int darken = s_connected ? 0 : 2;
  if (s_event == StageEventLaunch && stage_is_playing()) {
    darken = t < 300 ? 2 : t < 700 ? 1 : darken;  // the neon warms up
  }
  if (darken) {
    recolor(fb, s_neon_mask, horse, darken, false);
  } else if (stage_is_playing()) {
    fx_shimmer(fb, horse, s_neon_mask, (int32_t)t / 60);
  }
}

static void draw_lantern(GContext *ctx, uint32_t t) {
  const bool playing = stage_is_playing();
  const int f = playing ? fx_hash(t / 90, 3) % 4 : 0;
  static const uint8_t CORE[4] = {GColorPastelYellowARGB8, GColorIcterineARGB8, GColorChromeYellowARGB8,
                                  GColorWhiteARGB8};
  // Glowing eyes/mouth of the jack-o'-lantern.
  graphics_context_set_fill_color(ctx, (GColor) { .argb = CORE[f] });
  graphics_fill_rect(ctx, GRect(LANTERN.x - 2, LANTERN.y, 4, 2), 0, GCornerNone);
  graphics_context_set_fill_color(ctx, f == 2 ? GColorOrange : GColorChromeYellow);
  graphics_fill_rect(ctx, GRect(LANTERN.x - 4, LANTERN.y + 2, 2, 2), 0, GCornerNone);
  graphics_fill_rect(ctx, GRect(LANTERN.x + 2, LANTERN.y + 2, 2, 2), 0, GCornerNone);
  if (!playing || !s_connected) {
    return;
  }
  // Embers rising and drifting from the lantern.
  for (int i = 0; i < 4; i++) {
    const int32_t period = 1300 + i * 170;
    const int32_t e = ((int32_t)t + i * 377) % period;
    const int16_t y = LANTERN.y - 6 - e * 34 / period;
    const int16_t x = LANTERN.x + (int16_t)(fx_hash(i, 5) % 9) - 4 +
                      fx_sin(4, e * (TRIG_MAX_ANGLE / 900) + i * 9000);
    graphics_context_set_fill_color(ctx, e < period / 2 ? GColorChromeYellow : GColorOrange);
    if (e > period * 4 / 5) {
      graphics_context_set_fill_color(ctx, GColorBulgarianRose);
    }
    graphics_fill_rect(ctx, GRect(x & ~1, y & ~1, 2, 2), 0, GCornerNone);
  }
}

static void draw_date_sign(GContext *ctx) {
  graphics_context_set_fill_color(ctx, GColorBlack);
  graphics_fill_rect(ctx, SIGN, 0, GCornerNone);
  graphics_context_set_fill_color(ctx, GColorWindsorTan);
  graphics_fill_rect(ctx, GRect(SIGN.origin.x + 2, SIGN.origin.y + 2, SIGN.size.w - 4, SIGN.size.h - 4), 0,
                     GCornerNone);
  graphics_context_set_fill_color(ctx, GColorBulgarianRose);
  graphics_fill_rect(ctx, GRect(SIGN.origin.x + 4, SIGN.origin.y + 2, SIGN.size.w - 8, SIGN.size.h - 4), 0,
                     GCornerNone);
  const int16_t dw = fx_tiny_text_width(s_date, 2);
  fx_tiny_text(ctx, s_date, GPoint((SIGN.origin.x + (SIGN.size.w - dw) / 2) & ~1, SIGN.origin.y + 3), 2,
               GColorRajah);
}

// --- Frame -------------------------------------------------------------------

void scene_draw(GContext *ctx, GRect bounds, uint32_t t) {
  graphics_context_set_compositing_mode(ctx, GCompOpAssign);
  graphics_draw_bitmap_in_rect(ctx, s_bg, bounds);

  GBitmap *fb = graphics_capture_frame_buffer(ctx);
  if (fb) {
    draw_neon_horse(fb, t);
    draw_windows(fb, t);
    graphics_release_frame_buffer(ctx, fb);
  }

  draw_lantern(ctx, t);
  draw_date_sign(ctx);
  draw_time(ctx, t);
  draw_time_sparks(ctx, t);
  draw_bat(ctx, t);
}
