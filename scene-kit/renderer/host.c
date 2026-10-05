// Host renderer for living-scene watchfaces.
//
// Compiles the watchface's own scene.c + stage.c against the real Pebble SDK
// header and this file, which implements the drawing API on a 200x228 8-bit
// framebuffer. Renders every frame of one event (or a single resting frame)
// to PNG in a fraction of a second, so the agent can look at exact frames
// instead of sampling the QEMU emulator a screenshot at a time.
//
// It aims to match the watch closely but not perfectly (text metrics and
// antialiasing especially). The emulator capture stays the final check.

#include <pebble.h>
#include "stage.h"

#include <math.h>
#include <stdarg.h>
#include <sys/stat.h>

#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#include "stb_image.h"
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb_image_write.h"
#define STB_TRUETYPE_IMPLEMENTATION
#include "stb_truetype.h"

#include "host_resources.h"
#include "display_colors.h"

#define SCREEN_W 200
#define SCREEN_H 228

// Pebble draws custom-font glyphs a little above where the box's top suggests;
// calibrated against emulator screenshots of the same text.
#ifndef TEXT_Y_ADJUST
#define TEXT_Y_ADJUST 0
#endif

static void die(const char *fmt, ...) {
  va_list ap;
  va_start(ap, fmt);
  fprintf(stderr, "render: ");
  vfprintf(stderr, fmt, ap);
  fprintf(stderr, "\n");
  va_end(ap);
  exit(1);
}

// --- Types that the SDK keeps opaque ------------------------------------------

struct GBitmap {
  uint8_t *data;
  uint16_t stride;
  GBitmapFormat format;
  GRect bounds;
  bool owns_data;
};

struct GContext {
  GBitmap fb;
  GColor fill, stroke, text;
  uint8_t stroke_width;
  GCompOp comp;
  bool captured;
};

typedef struct {
  unsigned char *codepoint_ok;  // 0x10000 flags: which characters the resource includes
  int pixel_height;
  float scale;
  int ascent;
  stbtt_fontinfo info;
  unsigned char *ttf;
} HostFont;

struct FontInfo {
  HostFont f;
};

// --- Colors ------------------------------------------------------------------

static inline uint8_t level2(int v) {  // 0..255 -> 0..3
  return (uint8_t)((v + 42) / 85);
}

static inline void put(GContext *ctx, int x, int y, GColor c) {
  if (x < 0 || y < 0 || x >= SCREEN_W || y >= SCREEN_H || c.a == 0) {
    return;
  }
  uint8_t *p = &ctx->fb.data[y * ctx->fb.stride + x];
  if (c.a == 3) {
    *p = c.argb;
    return;
  }
  GColor d = (GColor) { .argb = *p };
  const int a = c.a;
  GColor o = {
    .r = (c.r * a + d.r * (3 - a) + 1) / 3,
    .g = (c.g * a + d.g * (3 - a) + 1) / 3,
    .b = (c.b * a + d.b * (3 - a) + 1) / 3,
    .a = 3,
  };
  *p = o.argb;
}

bool gcolor_equal(GColor8 x, GColor8 y) {
  return x.argb == y.argb || (x.a == 0 && y.a == 0);
}

GColor8 gcolor_legible_over(GColor8 bg) {
  return (bg.r * 299 + bg.g * 587 + bg.b * 114) / 1000 >= 2 ? GColorBlack : GColorWhite;
}

// --- Geometry helpers ---------------------------------------------------------

bool gpoint_equal(const GPoint *const a, const GPoint *const b) { return a->x == b->x && a->y == b->y; }
bool gsize_equal(const GSize *a, const GSize *b) { return a->w == b->w && a->h == b->h; }
bool grect_equal(const GRect *const a, const GRect *const b) {
  return gpoint_equal(&a->origin, &b->origin) && gsize_equal(&a->size, &b->size);
}
bool grect_is_empty(const GRect *const r) { return r->size.w == 0 || r->size.h == 0; }
void grect_standardize(GRect *r) {
  if (r->size.w < 0) { r->origin.x += r->size.w; r->size.w = -r->size.w; }
  if (r->size.h < 0) { r->origin.y += r->size.h; r->size.h = -r->size.h; }
}
void grect_clip(GRect *const r, const GRect *const c) {
  int x0 = r->origin.x > c->origin.x ? r->origin.x : c->origin.x;
  int y0 = r->origin.y > c->origin.y ? r->origin.y : c->origin.y;
  int x1 = r->origin.x + r->size.w < c->origin.x + c->size.w ? r->origin.x + r->size.w : c->origin.x + c->size.w;
  int y1 = r->origin.y + r->size.h < c->origin.y + c->size.h ? r->origin.y + r->size.h : c->origin.y + c->size.h;
  *r = GRect(x0, y0, x1 > x0 ? x1 - x0 : 0, y1 > y0 ? y1 - y0 : 0);
}
bool grect_contains_point(const GRect *r, const GPoint *p) {
  return p->x >= r->origin.x && p->y >= r->origin.y && p->x < r->origin.x + r->size.w &&
         p->y < r->origin.y + r->size.h;
}
GPoint grect_center_point(const GRect *r) {
  return GPoint(r->origin.x + r->size.w / 2, r->origin.y + r->size.h / 2);
}
GRect grect_crop(GRect r, const int32_t c) {
  return GRect(r.origin.x + c, r.origin.y + c, r.size.w - 2 * c, r.size.h - 2 * c);
}
GRect grect_inset(GRect r, GEdgeInsets i) {
  return GRect(r.origin.x + i.left, r.origin.y + i.top, r.size.w - i.left - i.right, r.size.h - i.top - i.bottom);
}

// --- Trig ------------------------------------------------------------------------

int32_t sin_lookup(int32_t angle) {
  return (int32_t)lround(sin(angle * 2.0 * M_PI / TRIG_MAX_ANGLE) * TRIG_MAX_RATIO);
}
int32_t cos_lookup(int32_t angle) {
  return (int32_t)lround(cos(angle * 2.0 * M_PI / TRIG_MAX_ANGLE) * TRIG_MAX_RATIO);
}
int32_t atan2_lookup(int16_t y, int16_t x) {
  double a = atan2((double)y, (double)x);
  if (a < 0) a += 2 * M_PI;
  return (int32_t)lround(a * TRIG_MAX_ANGLE / (2 * M_PI)) % TRIG_MAX_ANGLE;
}

// --- Misc services ---------------------------------------------------------------

static bool s_24h = true;
bool clock_is_24h_style(void) { return s_24h; }

void app_log(uint8_t level, const char *file, int line, const char *fmt, ...) {
  va_list ap;
  va_start(ap, fmt);
  fprintf(stderr, "[%s:%d] ", file, line);
  vfprintf(stderr, fmt, ap);
  fprintf(stderr, "\n");
  va_end(ap);
}

// --- Resources ------------------------------------------------------------------

static const HostResource *find_resource(uint32_t id) {
  for (int i = 0; i < HOST_RESOURCE_COUNT; i++) {
    if (HOST_RESOURCES[i].id == id) {
      return &HOST_RESOURCES[i];
    }
  }
  die("unknown resource id %u", id);
  return NULL;
}

ResHandle resource_get_handle(uint32_t resource_id) {
  return (ResHandle)(uintptr_t)resource_id;
}

static unsigned char *read_file(const char *path, size_t *size) {
  FILE *f = fopen(path, "rb");
  if (!f) die("cannot open %s", path);
  fseek(f, 0, SEEK_END);
  long n = ftell(f);
  fseek(f, 0, SEEK_SET);
  unsigned char *buf = malloc(n);
  if (fread(buf, 1, n, f) != (size_t)n) die("cannot read %s", path);
  fclose(f);
  if (size) *size = n;
  return buf;
}

// --- Bitmaps -----------------------------------------------------------------------

static uint16_t stride_for(GBitmapFormat fmt, int w) {
  return fmt == GBitmapFormat1Bit ? (uint16_t)(((w + 31) / 32) * 4) : (uint16_t)w;
}

GBitmap *gbitmap_create_blank(GSize size, GBitmapFormat format) {
  if (format != GBitmapFormat8Bit && format != GBitmapFormat1Bit) {
    format = GBitmapFormat8Bit;
  }
  GBitmap *b = calloc(1, sizeof(GBitmap));
  b->format = format;
  b->stride = stride_for(format, size.w);
  b->bounds = GRect(0, 0, size.w, size.h);
  b->data = calloc(b->stride * size.h, 1);
  b->owns_data = true;
  return b;
}

static GBitmap *bitmap_from_rgba(const unsigned char *px, int w, int h, int memory_format) {
  const bool one_bit = memory_format == HOST_FORMAT_1BIT;
  GBitmap *b = gbitmap_create_blank(GSize(w, h), one_bit ? GBitmapFormat1Bit : GBitmapFormat8Bit);
  for (int y = 0; y < h; y++) {
    for (int x = 0; x < w; x++) {
      const unsigned char *p = &px[(y * w + x) * 4];
      if (one_bit) {
        const int luma = (p[0] * 299 + p[1] * 587 + p[2] * 114) / 1000;
        if (luma >= 128 && p[3] >= 128) {
          b->data[y * b->stride + x / 8] |= 1 << (x % 8);
        }
      } else {
        GColor c = { .r = level2(p[0]), .g = level2(p[1]), .b = level2(p[2]), .a = level2(p[3]) };
        b->data[y * b->stride + x] = c.argb;
      }
    }
  }
  return b;
}

GBitmap *gbitmap_create_with_resource(uint32_t resource_id) {
  const HostResource *r = find_resource(resource_id);
  int w, h, n;
  unsigned char *px = stbi_load(r->path, &w, &h, &n, 4);
  if (!px) die("cannot decode %s as PNG", r->path);
  GBitmap *b = bitmap_from_rgba(px, w, h, r->memory_format);
  stbi_image_free(px);
  return b;
}

GBitmap *gbitmap_create_from_png_data(const uint8_t *png, size_t size) {
  int w, h, n;
  unsigned char *px = stbi_load_from_memory(png, (int)size, &w, &h, &n, 4);
  if (!px) return NULL;
  GBitmap *b = bitmap_from_rgba(px, w, h, HOST_FORMAT_DEFAULT);
  stbi_image_free(px);
  return b;
}

GBitmap *gbitmap_create_as_sub_bitmap(const GBitmap *base, GRect sub) {
  GBitmap *b = calloc(1, sizeof(GBitmap));
  *b = *base;
  b->owns_data = false;
  grect_clip(&sub, &base->bounds);
  b->bounds = sub;
  return b;
}

void gbitmap_destroy(GBitmap *b) {
  if (!b) return;
  if (b->owns_data) free(b->data);
  free(b);
}

uint16_t gbitmap_get_bytes_per_row(const GBitmap *b) { return b->stride; }
GBitmapFormat gbitmap_get_format(const GBitmap *b) { return b->format; }
uint8_t *gbitmap_get_data(const GBitmap *b) { return b->data; }
GRect gbitmap_get_bounds(const GBitmap *b) { return b->bounds; }
void gbitmap_set_bounds(GBitmap *b, GRect r) { b->bounds = r; }
GColor *gbitmap_get_palette(const GBitmap *b) { return NULL; }
void gbitmap_set_palette(GBitmap *b, GColor *p, bool f) { (void)b; (void)p; (void)f; }

GBitmapDataRowInfo gbitmap_get_data_row_info(const GBitmap *b, uint16_t y) {
  return (GBitmapDataRowInfo) {
    .data = b->data + y * b->stride,
    .min_x = b->bounds.origin.x,
    .max_x = b->bounds.origin.x + b->bounds.size.w - 1,
  };
}

// APNG sequences aren't supported on the host: scenes must fall back to a
// static bitmap when creation returns NULL (they have to on low memory anyway).
GBitmapSequence *gbitmap_sequence_create_with_resource(uint32_t resource_id) { return NULL; }
void gbitmap_sequence_destroy(GBitmapSequence *s) { (void)s; }

static GColor bitmap_px(const GBitmap *b, int x, int y) {
  if (b->format == GBitmapFormat1Bit) {
    const bool on = (b->data[y * b->stride + x / 8] >> (x % 8)) & 1;
    return on ? GColorWhite : GColorBlack;
  }
  return (GColor) { .argb = b->data[y * b->stride + x] };
}

// --- Context ------------------------------------------------------------------------

void graphics_context_set_stroke_color(GContext *ctx, GColor c) { ctx->stroke = c; }
void graphics_context_set_fill_color(GContext *ctx, GColor c) { ctx->fill = c; }
void graphics_context_set_text_color(GContext *ctx, GColor c) { ctx->text = c; }
void graphics_context_set_compositing_mode(GContext *ctx, GCompOp m) { ctx->comp = m; }
void graphics_context_set_antialiased(GContext *ctx, bool e) { (void)ctx; (void)e; }
void graphics_context_set_stroke_width(GContext *ctx, uint8_t w) { ctx->stroke_width = w ? w : 1; }

GBitmap *graphics_capture_frame_buffer(GContext *ctx) {
  if (ctx->captured) return NULL;
  ctx->captured = true;
  return &ctx->fb;
}
GBitmap *graphics_capture_frame_buffer_format(GContext *ctx, GBitmapFormat f) {
  return f == GBitmapFormat8Bit ? graphics_capture_frame_buffer(ctx) : NULL;
}
bool graphics_release_frame_buffer(GContext *ctx, GBitmap *b) {
  ctx->captured = false;
  return true;
}
bool graphics_frame_buffer_is_captured(GContext *ctx) { return ctx->captured; }

// --- Primitives ------------------------------------------------------------------------

static bool in_round_corner(int x, int y, GRect r, int rad, GCornerMask corners) {
  if (rad <= 0) return false;
  const int x0 = r.origin.x, y0 = r.origin.y, x1 = r.origin.x + r.size.w - 1, y1 = r.origin.y + r.size.h - 1;
  int cx, cy;
  if ((corners & GCornerTopLeft) && x < x0 + rad && y < y0 + rad) { cx = x0 + rad; cy = y0 + rad; }
  else if ((corners & GCornerTopRight) && x > x1 - rad && y < y0 + rad) { cx = x1 - rad; cy = y0 + rad; }
  else if ((corners & GCornerBottomLeft) && x < x0 + rad && y > y1 - rad) { cx = x0 + rad; cy = y1 - rad; }
  else if ((corners & GCornerBottomRight) && x > x1 - rad && y > y1 - rad) { cx = x1 - rad; cy = y1 - rad; }
  else return false;
  const int dx = x - cx, dy = y - cy;
  return dx * dx + dy * dy > rad * rad;
}

void graphics_fill_rect(GContext *ctx, GRect r, uint16_t radius, GCornerMask corners) {
  grect_standardize(&r);
  for (int y = r.origin.y; y < r.origin.y + r.size.h; y++)
    for (int x = r.origin.x; x < r.origin.x + r.size.w; x++)
      if (!in_round_corner(x, y, r, radius, corners)) put(ctx, x, y, ctx->fill);
}

void graphics_draw_pixel(GContext *ctx, GPoint p) { put(ctx, p.x, p.y, ctx->stroke); }

static void stamp(GContext *ctx, int x, int y, int w, GColor c) {
  if (w <= 1) { put(ctx, x, y, c); return; }
  const int r = w / 2;
  for (int dy = -r; dy <= r; dy++)
    for (int dx = -r; dx <= r; dx++)
      if (dx * dx + dy * dy <= r * r + r) put(ctx, x + dx, y + dy, c);
}

static void line(GContext *ctx, GPoint a, GPoint b, int w, GColor c) {
  int x0 = a.x, y0 = a.y, x1 = b.x, y1 = b.y;
  int dx = abs(x1 - x0), sx = x0 < x1 ? 1 : -1, dy = -abs(y1 - y0), sy = y0 < y1 ? 1 : -1, err = dx + dy;
  for (;;) {
    stamp(ctx, x0, y0, w, c);
    if (x0 == x1 && y0 == y1) break;
    int e2 = 2 * err;
    if (e2 >= dy) { err += dy; x0 += sx; }
    if (e2 <= dx) { err += dx; y0 += sy; }
  }
}

void graphics_draw_line(GContext *ctx, GPoint p0, GPoint p1) { line(ctx, p0, p1, ctx->stroke_width, ctx->stroke); }

void graphics_draw_rect(GContext *ctx, GRect r) {
  grect_standardize(&r);
  if (r.size.w == 0 || r.size.h == 0) return;
  const int x1 = r.origin.x + r.size.w - 1, y1 = r.origin.y + r.size.h - 1;
  for (int x = r.origin.x; x <= x1; x++) { put(ctx, x, r.origin.y, ctx->stroke); put(ctx, x, y1, ctx->stroke); }
  for (int y = r.origin.y; y <= y1; y++) { put(ctx, r.origin.x, y, ctx->stroke); put(ctx, x1, y, ctx->stroke); }
}

void graphics_draw_round_rect(GContext *ctx, GRect r, uint16_t radius) {
  grect_standardize(&r);
  for (int y = r.origin.y; y < r.origin.y + r.size.h; y++)
    for (int x = r.origin.x; x < r.origin.x + r.size.w; x++) {
      if (in_round_corner(x, y, r, radius, GCornersAll)) continue;
      const bool edge = x == r.origin.x || y == r.origin.y || x == r.origin.x + r.size.w - 1 ||
                        y == r.origin.y + r.size.h - 1 ||
                        in_round_corner(x - 1, y, r, radius, GCornersAll) || in_round_corner(x + 1, y, r, radius, GCornersAll) ||
                        in_round_corner(x, y - 1, r, radius, GCornersAll) || in_round_corner(x, y + 1, r, radius, GCornersAll);
      if (edge) put(ctx, x, y, ctx->stroke);
    }
}

void graphics_fill_circle(GContext *ctx, GPoint p, uint16_t radius) {
  const int r = radius;
  for (int dy = -r; dy <= r; dy++)
    for (int dx = -r; dx <= r; dx++)
      if (dx * dx + dy * dy <= r * r + r) put(ctx, p.x + dx, p.y + dy, ctx->fill);
}

void graphics_draw_circle(GContext *ctx, GPoint p, uint16_t radius) {
  const int steps = radius * 8 + 8;
  for (int i = 0; i < steps; i++) {
    const double a = 2 * M_PI * i / steps;
    stamp(ctx, p.x + (int)lround(cos(a) * radius), p.y + (int)lround(sin(a) * radius), ctx->stroke_width, ctx->stroke);
  }
}

// Pebble angles: 0 at 12 o'clock, clockwise, TRIG_MAX_ANGLE per turn.
static void oval_axes(GRect rect, GOvalScaleMode mode, double *cx, double *cy, double *rx, double *ry) {
  *cx = rect.origin.x + (rect.size.w - 1) / 2.0;
  *cy = rect.origin.y + (rect.size.h - 1) / 2.0;
  *rx = (rect.size.w - 1) / 2.0;
  *ry = (rect.size.h - 1) / 2.0;
  if (mode == GOvalScaleModeFitCircle) { *rx = *ry = fmin(*rx, *ry); }
  else if (mode == GOvalScaleModeFillCircle) { *rx = *ry = fmax(*rx, *ry); }
}

GPoint gpoint_from_polar(GRect rect, GOvalScaleMode mode, int32_t angle) {
  double cx, cy, rx, ry;
  oval_axes(rect, mode, &cx, &cy, &rx, &ry);
  const double a = angle * 2 * M_PI / TRIG_MAX_ANGLE;
  return GPoint((int16_t)lround(cx + sin(a) * rx), (int16_t)lround(cy - cos(a) * ry));
}

GRect grect_centered_from_polar(GRect rect, GOvalScaleMode mode, int32_t angle, GSize size) {
  GPoint c = gpoint_from_polar(rect, mode, angle);
  return GRect(c.x - size.w / 2, c.y - size.h / 2, size.w, size.h);
}

void graphics_draw_arc(GContext *ctx, GRect rect, GOvalScaleMode mode, int32_t a0, int32_t a1) {
  double cx, cy, rx, ry;
  oval_axes(rect, mode, &cx, &cy, &rx, &ry);
  const int steps = (int)((rx + ry) * 4) + 16;
  for (int i = 0; i <= steps; i++) {
    const double a = (a0 + (double)(a1 - a0) * i / steps) * 2 * M_PI / TRIG_MAX_ANGLE;
    stamp(ctx, (int)lround(cx + sin(a) * rx), (int)lround(cy - cos(a) * ry), ctx->stroke_width, ctx->stroke);
  }
}

void graphics_fill_radial(GContext *ctx, GRect rect, GOvalScaleMode mode, uint16_t inset, int32_t a0, int32_t a1) {
  double cx, cy, rx, ry;
  oval_axes(rect, mode, &cx, &cy, &rx, &ry);
  for (int y = (int)(cy - ry) - 1; y <= (int)(cy + ry) + 1; y++)
    for (int x = (int)(cx - rx) - 1; x <= (int)(cx + rx) + 1; x++) {
      const double nx = (x - cx), ny = (y - cy);
      const double d = sqrt((nx * nx) / (rx * rx + 1e-9) + (ny * ny) / (ry * ry + 1e-9));
      const double r_in = 1.0 - inset / fmax(rx, 1.0);
      if (d > 1.0 || d < r_in) continue;
      double a = atan2(nx, -ny);
      if (a < 0) a += 2 * M_PI;
      int32_t ang = (int32_t)(a * TRIG_MAX_ANGLE / (2 * M_PI));
      int32_t s = a0, e = a1;
      while (ang < s) ang += TRIG_MAX_ANGLE;
      if (ang <= e) put(ctx, x, y, ctx->fill);
    }
}

// --- Paths -------------------------------------------------------------------------------

GPath *gpath_create(const GPathInfo *init) {
  GPath *p = calloc(1, sizeof(GPath));
  p->num_points = init->num_points;
  p->points = malloc(sizeof(GPoint) * init->num_points);
  memcpy(p->points, init->points, sizeof(GPoint) * init->num_points);
  return p;
}
void gpath_destroy(GPath *p) {
  if (!p) return;
  free(p->points);
  free(p);
}
void gpath_rotate_to(GPath *p, int32_t angle) { p->rotation = angle; }
void gpath_move_to(GPath *p, GPoint pt) { p->offset = pt; }

static void path_points(const GPath *p, double *xs, double *ys) {
  const double c = cos(p->rotation * 2 * M_PI / TRIG_MAX_ANGLE), s = sin(p->rotation * 2 * M_PI / TRIG_MAX_ANGLE);
  for (uint32_t i = 0; i < p->num_points; i++) {
    xs[i] = p->points[i].x * c - p->points[i].y * s + p->offset.x;
    ys[i] = p->points[i].x * s + p->points[i].y * c + p->offset.y;
  }
}

void gpath_draw_filled(GContext *ctx, GPath *p) {
  if (p->num_points < 3) return;
  double xs[256], ys[256];
  const int n = p->num_points > 256 ? 256 : (int)p->num_points;
  path_points(p, xs, ys);
  double miny = ys[0], maxy = ys[0];
  for (int i = 1; i < n; i++) { miny = fmin(miny, ys[i]); maxy = fmax(maxy, ys[i]); }
  for (int y = (int)floor(miny); y <= (int)ceil(maxy); y++) {
    double nodes[256];
    int k = 0;
    const double sy = y + 0.5;
    for (int i = 0, j = n - 1; i < n; j = i++) {
      if ((ys[i] < sy && ys[j] >= sy) || (ys[j] < sy && ys[i] >= sy)) {
        nodes[k++] = xs[i] + (sy - ys[i]) / (ys[j] - ys[i]) * (xs[j] - xs[i]);
      }
    }
    for (int a = 0; a < k; a++)
      for (int b = a + 1; b < k; b++)
        if (nodes[b] < nodes[a]) { double t = nodes[a]; nodes[a] = nodes[b]; nodes[b] = t; }
    for (int a = 0; a + 1 < k; a += 2)
      for (int x = (int)ceil(nodes[a] - 0.5); x <= (int)floor(nodes[a + 1] - 0.5); x++) put(ctx, x, y, ctx->fill);
  }
}

static void path_outline(GContext *ctx, GPath *p, bool closed) {
  double xs[256], ys[256];
  const int n = p->num_points > 256 ? 256 : (int)p->num_points;
  path_points(p, xs, ys);
  for (int i = 0; i + 1 < n + (closed ? 1 : 0); i++) {
    const int j = (i + 1) % n;
    line(ctx, GPoint((int16_t)lround(xs[i]), (int16_t)lround(ys[i])), GPoint((int16_t)lround(xs[j]), (int16_t)lround(ys[j])),
         ctx->stroke_width, ctx->stroke);
  }
}
void gpath_draw_outline(GContext *ctx, GPath *p) { path_outline(ctx, p, true); }
void gpath_draw_outline_open(GContext *ctx, GPath *p) { path_outline(ctx, p, false); }

// --- Bitmap drawing -----------------------------------------------------------------------

void graphics_draw_bitmap_in_rect(GContext *ctx, const GBitmap *b, GRect rect) {
  if (!b) return;
  const GRect src = b->bounds;
  if (src.size.w <= 0 || src.size.h <= 0) return;
  for (int y = 0; y < rect.size.h; y++)
    for (int x = 0; x < rect.size.w; x++) {
      // Pebble tiles the bitmap when the rect is larger than it.
      const int sx = src.origin.x + x % src.size.w, sy = src.origin.y + y % src.size.h;
      GColor c = bitmap_px(b, sx, sy);
      const int dx = rect.origin.x + x, dy = rect.origin.y + y;
      if (b->format == GBitmapFormat1Bit) {
        const bool on = c.argb == GColorWhite.argb;
        switch (ctx->comp) {
          case GCompOpAssign: put(ctx, dx, dy, on ? GColorWhite : GColorBlack); break;
          case GCompOpAssignInverted: put(ctx, dx, dy, on ? GColorBlack : GColorWhite); break;
          case GCompOpOr: case GCompOpSet: if (on) put(ctx, dx, dy, GColorWhite); break;
          case GCompOpAnd: case GCompOpClear: if (!on) put(ctx, dx, dy, GColorBlack); break;
        }
      } else if (ctx->comp == GCompOpSet) {
        put(ctx, dx, dy, c);  // alpha-blended
      } else {
        c.a = 3;
        put(ctx, dx, dy, c);
      }
    }
}

// --- Fonts and text --------------------------------------------------------------------------

static void parse_charset(unsigned char *ok, const char *regex) {
  // Supports the "[...]" character-class form used in package.json, with ranges.
  if (!regex || !regex[0]) { memset(ok, 1, 0x10000); return; }
  const char *p = regex;
  if (*p == '[') p++;
  while (*p && *p != ']') {
    unsigned char c = (unsigned char)*p;
    if (c == '\\' && p[1]) { p++; c = (unsigned char)*p; }
    if (p[1] == '-' && p[2] && p[2] != ']') {
      for (int k = c; k <= (unsigned char)p[2]; k++) ok[k] = 1;
      p += 3;
    } else {
      ok[c] = 1;
      p++;
    }
  }
}

static GFont load_font(const char *path, int pixel_height, const char *regex) {
  struct FontInfo *fi = calloc(1, sizeof(struct FontInfo));
  HostFont *f = &fi->f;
  f->ttf = read_file(path, NULL);
  if (!stbtt_InitFont(&f->info, f->ttf, stbtt_GetFontOffsetForIndex(f->ttf, 0))) die("bad font %s", path);
  f->pixel_height = pixel_height;
  f->scale = stbtt_ScaleForMappingEmToPixels(&f->info, (float)pixel_height);
  int asc, desc, gap;
  stbtt_GetFontVMetrics(&f->info, &asc, &desc, &gap);
  f->ascent = (int)lroundf(asc * f->scale);
  f->codepoint_ok = calloc(0x10000, 1);
  parse_charset(f->codepoint_ok, regex);
  return fi;
}

GFont fonts_load_custom_font(ResHandle handle) {
  const HostResource *r = find_resource((uint32_t)(uintptr_t)handle);
  if (r->kind != HOST_KIND_FONT) die("resource %s is not a font", r->name);
  return load_font(r->path, r->pixel_height, r->char_regex);
}

void fonts_unload_custom_font(GFont font) {
  if (!font) return;
  free(font->f.ttf);
  free(font->f.codepoint_ok);
  free(font);
}

// System fonts aren't available as TTFs; approximate them with the kit's pixel
// font at the size in the key (e.g. RESOURCE_ID_GOTHIC_24 -> 24px).
GFont fonts_get_system_font(const char *key) {
  static GFont cache[128];
  int size = 18;
  for (const char *p = key; *p; p++) {
    if (*p >= '0' && *p <= '9') { size = atoi(p); break; }
  }
  if (size <= 0 || size >= 128) size = 18;
  if (!cache[size]) cache[size] = load_font(HOST_FALLBACK_FONT, size, NULL);
  return cache[size];
}

static int glyph_advance(HostFont *f, int cp) {
  if (cp < 0x10000 && !f->codepoint_ok[cp]) return 0;
  int adv, lsb;
  stbtt_GetCodepointHMetrics(&f->info, cp, &adv, &lsb);
  return (int)lroundf(adv * f->scale);
}

static int text_width(HostFont *f, const char *s, int len) {
  int w = 0;
  for (int i = 0; i < len; i++) w += glyph_advance(f, (unsigned char)s[i]);
  return w;
}

static void draw_glyph(GContext *ctx, HostFont *f, int cp, int x, int baseline) {
  if (cp < 0x10000 && !f->codepoint_ok[cp]) return;
  int w, h, xo, yo;
  unsigned char *bm = stbtt_GetCodepointBitmap(&f->info, f->scale, f->scale, cp, &w, &h, &xo, &yo);
  if (!bm) return;
  for (int y = 0; y < h; y++)
    for (int xx = 0; xx < w; xx++)
      if (bm[y * w + xx] >= 128) put(ctx, x + xo + xx, baseline + yo + y, ctx->text);
  stbtt_FreeBitmap(bm, NULL);
}

// Word-wrap `text` into lines that fit `width`; calls fn for each line.
typedef void (*LineFn)(const char *s, int len, int index, void *data);
static int layout_lines(HostFont *f, const char *text, int width, GTextOverflowMode mode, LineFn fn, void *data) {
  int count = 0;
  const char *p = text;
  while (*p) {
    const char *line_start = p, *last_break = NULL;
    int len = 0;
    while (p[len] && p[len] != '\n') {
      if (p[len] == ' ') last_break = p + len;
      if (text_width(f, p, len + 1) > width && len > 0) break;
      len++;
    }
    int take = len;
    if (p[len] && p[len] != '\n' && last_break && last_break > p) take = (int)(last_break - p);
    if (fn) fn(line_start, take, count, data);
    count++;
    p += take;
    while (*p == ' ') p++;
    if (*p == '\n') p++;
  }
  return count;
}

typedef struct {
  GContext *ctx;
  HostFont *f;
  GRect box;
  GTextAlignment align;
  int line_h;
} DrawData;

static void draw_line_fn(const char *s, int len, int index, void *data) {
  DrawData *d = data;
  const int top = d->box.origin.y + index * d->line_h;
  if (index > 0 && top + d->line_h > d->box.origin.y + d->box.size.h) return;
  const int w = text_width(d->f, s, len);
  int x = d->box.origin.x;
  if (d->align == GTextAlignmentCenter) x += (d->box.size.w - w) / 2;
  else if (d->align == GTextAlignmentRight) x += d->box.size.w - w;
  const int baseline = top + d->f->ascent + TEXT_Y_ADJUST;
  for (int i = 0; i < len; i++) {
    draw_glyph(d->ctx, d->f, (unsigned char)s[i], x, baseline);
    x += glyph_advance(d->f, (unsigned char)s[i]);
  }
}

void graphics_draw_text(GContext *ctx, const char *text, GFont const font, const GRect box,
                        const GTextOverflowMode mode, const GTextAlignment align, GTextAttributes *attrs) {
  if (!text || !font) return;
  DrawData d = { ctx, &font->f, box, align, font->f.pixel_height };
  layout_lines(&font->f, text, box.size.w, mode, draw_line_fn, &d);
}

GSize graphics_text_layout_get_content_size(const char *text, GFont const font, const GRect box,
                                            const GTextOverflowMode mode, const GTextAlignment align) {
  if (!text || !font) return GSize(0, 0);
  const int lines = layout_lines(&font->f, text, box.size.w, mode, NULL, NULL);
  int w = 0;
  const char *p = text;
  while (*p) {
    int len = 0;
    while (p[len] && p[len] != '\n') len++;
    const int lw = text_width(&font->f, p, len);
    if (lw > w) w = lw;
    p += len;
    if (*p) p++;
  }
  if (w > box.size.w) w = box.size.w;
  return GSize(w, lines * font->f.pixel_height);
}

GTextAttributes *graphics_text_attributes_create(void) { return NULL; }
void graphics_text_attributes_destroy(GTextAttributes *a) { (void)a; }

// --- Engine hooks the scene may call -----------------------------------------------------------

static bool s_playing;
static GContext s_ctx;

bool stage_is_playing(void) { return s_playing; }
void stage_redraw(void) {}

// --- Driver ----------------------------------------------------------------------------------------

static bool s_raw_colors;

static void write_png(const char *path) {
  static unsigned char rgb[SCREEN_W * SCREEN_H * 3];
  for (int i = 0; i < SCREEN_W * SCREEN_H; i++) {
    GColor c = { .argb = s_ctx.fb.data[i] };
    if (s_raw_colors) {
      rgb[i * 3] = c.r * 85;
      rgb[i * 3 + 1] = c.g * 85;
      rgb[i * 3 + 2] = c.b * 85;
    } else {
      memcpy(&rgb[i * 3], DISPLAY_COLORS[(c.r << 4) | (c.g << 2) | c.b], 3);
    }
  }
  if (!stbi_write_png(path, SCREEN_W, SCREEN_H, 3, rgb, SCREEN_W * 3)) die("cannot write %s", path);
}

static void draw_frame(uint32_t t) {
  memset(s_ctx.fb.data, GColorBlack.argb, SCREEN_W * SCREEN_H);
  s_ctx.fill = GColorBlack;
  s_ctx.stroke = GColorBlack;
  s_ctx.text = GColorBlack;
  s_ctx.stroke_width = 1;
  s_ctx.comp = GCompOpAssign;
  s_ctx.captured = false;
  scene_draw(&s_ctx, GRect(0, 0, SCREEN_W, SCREEN_H), t);
}

static bool parse_hhmm(const char *s, struct tm *tm) {
  int h, m;
  if (sscanf(s, "%d:%d", &h, &m) != 2) return false;
  tm->tm_hour = h;
  tm->tm_min = m;
  tm->tm_sec = 0;
  return true;
}

static void usage(void) {
  fprintf(stderr,
    "usage: render --out DIR [--event minute|tap|launch] [--time HH:MM] [--prev HH:MM]\n"
    "              [--date YYYY-MM-DD] [--battery 0-100] [--charging] [--bt on|off] [--12h]\n"
    "              [--step MS] [--rest-only] [--raw-colors]\n");
  exit(2);
}

int main(int argc, char **argv) {
  const char *out = NULL, *event_s = "minute", *time_s = "10:09", *prev_s = NULL, *date_s = "2026-09-28";
  int battery = 80, step = STAGE_FRAME_MS;
  bool charging = false, bt = true, rest_only = false;
  for (int i = 1; i < argc; i++) {
    const char *a = argv[i];
    #define NEXT (i + 1 < argc ? argv[++i] : (usage(), ""))
    if (!strcmp(a, "--out")) out = NEXT;
    else if (!strcmp(a, "--event")) event_s = NEXT;
    else if (!strcmp(a, "--time")) time_s = NEXT;
    else if (!strcmp(a, "--prev")) prev_s = NEXT;
    else if (!strcmp(a, "--date")) date_s = NEXT;
    else if (!strcmp(a, "--battery")) battery = atoi(NEXT);
    else if (!strcmp(a, "--charging")) charging = true;
    else if (!strcmp(a, "--bt")) bt = strcmp(NEXT, "off") != 0;
    else if (!strcmp(a, "--12h")) s_24h = false;
    else if (!strcmp(a, "--step")) step = atoi(NEXT);
    else if (!strcmp(a, "--rest-only")) rest_only = true;
    else if (!strcmp(a, "--raw-colors")) s_raw_colors = true;
    else usage();
  }
  if (!out || step <= 0) usage();
  mkdir(out, 0755);

  StageEvent event = !strcmp(event_s, "tap") ? StageEventTap : !strcmp(event_s, "launch") ? StageEventLaunch : StageEventMinute;

  struct tm now = {0};
  int y, mo, d;
  if (sscanf(date_s, "%d-%d-%d", &y, &mo, &d) != 3) usage();
  now.tm_year = y - 1900;
  now.tm_mon = mo - 1;
  now.tm_mday = d;
  if (!parse_hhmm(time_s, &now)) usage();
  now.tm_isdst = -1;
  time_t tt = mktime(&now);
  now = *localtime(&tt);  // fills in the weekday
  struct tm prev = now;
  if (prev_s) {
    parse_hhmm(prev_s, &prev);
  } else {
    time_t pt = tt - 60;
    prev = *localtime(&pt);
  }

  s_ctx.fb.format = GBitmapFormat8Bit;
  s_ctx.fb.stride = SCREEN_W;
  s_ctx.fb.bounds = GRect(0, 0, SCREEN_W, SCREEN_H);
  s_ctx.fb.data = calloc(SCREEN_W * SCREEN_H, 1);

  scene_load();
  scene_battery((BatteryChargeState) { .charge_percent = (uint8_t)battery, .is_charging = charging, .is_plugged = charging });
  scene_bluetooth(bt);

  // The engine plays a launch event when the face opens; a minute event then
  // animates from the previous time.
  if (event == StageEventMinute) {
    scene_begin(StageEventLaunch, &prev);
  } else if (event == StageEventTap) {
    scene_begin(StageEventLaunch, &now);
  }
  scene_begin(event, &now);
  const uint32_t duration = scene_event_duration(event);

  char path[1024];
  int frames = 0;
  if (!rest_only) {
    s_playing = true;
    for (uint32_t t = 0; t < duration; t += step) {
      draw_frame(t);
      snprintf(path, sizeof(path), "%s/frame_%03d.png", out, frames++);
      write_png(path);
    }
  }
  s_playing = false;
  draw_frame(duration);
  snprintf(path, sizeof(path), "%s/rest.png", out);
  write_png(path);

  scene_unload();
  printf("rendered %d frames (%u ms event, %d ms step) + rest.png -> %s\n", frames, duration, step, out);
  return 0;
}
