#include "draw.h"
#include "glyph.h"

// ---- theme ------------------------------------------------------------------------

Theme theme_for(GRect b) {
  Theme t;
  t.w = b.size.w;
  t.h = b.size.h;
  t.round = PBL_IF_ROUND_ELSE(true, false);
  t.c = GPoint(t.w / 2, t.h / 2);
  bool large = t.w >= 200;
  t.small = fonts_get_system_font(large ? FONT_KEY_GOTHIC_18 : FONT_KEY_GOTHIC_14);
  t.small_bold = fonts_get_system_font(large ? FONT_KEY_GOTHIC_18_BOLD : FONT_KEY_GOTHIC_14_BOLD);
  t.medium = fonts_get_system_font(large ? FONT_KEY_GOTHIC_24_BOLD : FONT_KEY_GOTHIC_18_BOLD);
  t.large = fonts_get_system_font(large ? FONT_KEY_GOTHIC_28_BOLD : FONT_KEY_GOTHIC_24_BOLD);
  // Digit boxes measured on the emulator.
  if (large) {
    t.num = fonts_get_system_font(FONT_KEY_LECO_42_NUMBERS);
    t.num_h = 48;
    t.num_top = 13;
    t.num_cap = 29;
  } else {
    t.num = fonts_get_system_font(FONT_KEY_LECO_32_BOLD_NUMBERS);
    t.num_h = 38;
    t.num_top = 10;
    t.num_cap = 22;
  }
  return t;
}

int X(const Theme *t, int v) { return v * t->w / 260; }
int Y(const Theme *t, int v) { return v * t->h / 260; }

static int isqrt(int32_t v) {
  if (v <= 0) return 0;
  int x = 0;
  while ((int32_t)(x + 1) * (x + 1) <= v) x++;
  return x;
}

int half_width(const Theme *t, int y, int margin) {
  if (!t->round) return t->w / 2 - margin;
  int r = t->w / 2;
  int d = y - t->c.y;
  int hw = isqrt(r * r - d * d) - margin;
  return hw > 10 ? hw : 10;
}

// ---- colours ----------------------------------------------------------------------

Band band_for_status(FlightStatus st) {
#ifdef PBL_COLOR
  switch (st) {
    case ST_SCHEDULED:
    case ST_BOARDING:
      return (Band){GColorIslamicGreen, GColorWhite, GColorMintGreen};
    case ST_DELAYED:
      return (Band){GColorChromeYellow, GColorBlack, GColorWindsorTan};
    case ST_DEPARTED:
      return (Band){GColorCobaltBlue, GColorWhite, GColorPictonBlue};
    case ST_LANDED:
      return (Band){GColorDarkGray, GColorWhite, GColorLightGray};
    case ST_CANCELLED:
    case ST_DIVERTED:
      return (Band){GColorRed, GColorWhite, GColorMelon};
    default:  // no live data
      return (Band){GColorLightGray, GColorBlack, GColorDarkGray};
  }
#else
  return (Band){GColorBlack, GColorWhite, GColorWhite};
#endif
}

Band band_arrival(void) {
  return (Band){PBL_IF_COLOR_ELSE(GColorTiffanyBlue, GColorBlack),
                PBL_IF_COLOR_ELSE(GColorBlack, GColorWhite),
                PBL_IF_COLOR_ELSE(GColorMidnightGreen, GColorWhite)};
}

Band band_aircraft(void) {
  return (Band){PBL_IF_COLOR_ELSE(GColorDarkGray, GColorBlack), GColorWhite,
                PBL_IF_COLOR_ELSE(GColorLightGray, GColorWhite)};
}

GColor accent_for_status(FlightStatus st) {
#ifdef PBL_COLOR
  if (st == ST_DELAYED) return GColorWindsorTan;  // yellow is too faint on white
  if (st == ST_UNKNOWN) return GColorDarkGray;
  return band_for_status(st).bg;
#else
  return GColorBlack;
#endif
}

// ---- formatting -------------------------------------------------------------------

void fmt_clock(time_t t, char *buf, size_t n, bool suffix) {
  struct tm *tm = localtime(&t);
  if (clock_is_24h_style()) {
    snprintf(buf, n, "%02d:%02d", tm->tm_hour, tm->tm_min);
  } else {
    int h = tm->tm_hour % 12;
    if (suffix) snprintf(buf, n, "%d:%02d%c", h ? h : 12, tm->tm_min, tm->tm_hour < 12 ? 'a' : 'p');
    else snprintf(buf, n, "%d:%02d", h ? h : 12, tm->tm_min);
  }
}

void fmt_hm(int32_t secs, char *buf, size_t n) {
  if (secs < 0) secs = 0;
  int32_t m = (secs + 59) / 60;
  snprintf(buf, n, "%d:%02d", (int)(m / 60), (int)(m % 60));
}

void fmt_duration(int32_t secs, char *buf, size_t n) {
  if (secs < 0) secs = 0;
  int32_t m = (secs + 59) / 60;
  if (m < 60) snprintf(buf, n, "%dm", (int)m);
  else if (m % 60 == 0) snprintf(buf, n, "%dh", (int)(m / 60));
  else snprintf(buf, n, "%dh %dm", (int)(m / 60), (int)(m % 60));
}

void fmt_ago(time_t t, time_t now, char *buf, size_t n) {
  if (!t) {
    snprintf(buf, n, "Not synced yet");
    return;
  }
  int32_t m = (now - t) / 60;
  if (m < 1) snprintf(buf, n, "Synced just now");
  else if (m < 60) snprintf(buf, n, "Synced %dm ago", (int)m);
  else if (m < 48 * 60) snprintf(buf, n, "Synced %dh ago", (int)(m / 60));
  else snprintf(buf, n, "Synced %dd ago", (int)(m / 1440));
}

void day_label(time_t t, time_t now, char *buf, size_t n) {
  struct tm a = *localtime(&t);
  struct tm b = *localtime(&now);
  int diff = (a.tm_year - b.tm_year) * 366 + (a.tm_yday - b.tm_yday);
  if (diff == 0) snprintf(buf, n, "Today");
  else if (diff == 1) snprintf(buf, n, "Tomorrow");
  else if (diff == -1) snprintf(buf, n, "Yesterday");
  else strftime(buf, n, "%b %e", &a);
}

const char *status_label(FlightStatus st) {
  switch (st) {
    case ST_SCHEDULED: return "On time";
    case ST_DELAYED: return "Delayed";
    case ST_BOARDING: return "Boarding";
    case ST_DEPARTED: return "In the air";
    case ST_LANDED: return "Landed";
    case ST_CANCELLED: return "Cancelled";
    case ST_DIVERTED: return "Diverted";
    default: return "Scheduled";
  }
}

// ---- drawing ----------------------------------------------------------------------

void draw_text_in(GContext *ctx, const char *s, GFont font, GRect r, GTextAlignment a,
                  GColor c) {
  graphics_context_set_text_color(ctx, c);
  graphics_draw_text(ctx, s, font, r, GTextOverflowModeTrailingEllipsis, a, NULL);
}

void draw_text(GContext *ctx, const Theme *t, const char *s, GFont font, int y, int h,
               GColor c) {
  int hw = half_width(t, y + h / 2, 6);
  draw_text_in(ctx, s, font, GRect(t->c.x - hw, y, hw * 2, h), GTextAlignmentCenter, c);
}

static int text_w(const char *s, GFont f) {
  return graphics_text_layout_get_content_size(s, f, GRect(0, 0, 400, 60),
                                               GTextOverflowModeWordWrap, GTextAlignmentLeft).w;
}

// The fonts' arrow is a tinted fallback glyph, so it's drawn instead.
void draw_route(GContext *ctx, const Theme *t, const char *a, const char *b, GFont font,
                int y, int h, GColor c) {
  if (!a[0] || !b[0]) {
    draw_text(ctx, t, a[0] ? a : b, font, y, h, c);
    return;
  }
  int aw = text_w(a, font), bw = text_w(b, font);
  int arrow = h >= 30 ? 22 : 15, gap = h >= 30 ? 6 : 4;
  int x = t->c.x - (aw + bw + arrow + 2 * gap) / 2;
  draw_text_in(ctx, a, font, GRect(x, y, aw + 2, h), GTextAlignmentLeft, c);
  int ax = x + aw + gap, ay = y + h * 5 / 9, tip = ax + arrow - 2, head = h >= 30 ? 5 : 4;
  graphics_context_set_stroke_color(ctx, c);
  graphics_context_set_stroke_width(ctx, h >= 30 ? 3 : 2);
  graphics_draw_line(ctx, GPoint(ax, ay), GPoint(tip, ay));
  graphics_draw_line(ctx, GPoint(tip - head - 1, ay - head), GPoint(tip, ay));
  graphics_draw_line(ctx, GPoint(tip - head - 1, ay + head), GPoint(tip, ay));
  draw_text_in(ctx, b, font, GRect(ax + arrow + gap, y, bw + 2, h), GTextAlignmentLeft, c);
}

void draw_band(GContext *ctx, const Theme *t, int h, GColor band, GColor under, int32_t wipe) {
  int split = t->w * wipe / ANIMATION_NORMALIZED_MAX;
  graphics_context_set_fill_color(ctx, band);
  graphics_fill_rect(ctx, GRect(0, 0, split, h), 0, GCornerNone);
  if (split < t->w) {
    graphics_context_set_fill_color(ctx, under);
    graphics_fill_rect(ctx, GRect(split, 0, t->w - split, h), 0, GCornerNone);
  }
}

void draw_dots(GContext *ctx, const Theme *t, int y, int n, int active, GColor on, GColor off) {
  if (n < 2) return;
  bool large = t->w >= 200;
  int gap = large ? 12 : 9;
  int x0 = t->c.x - (n - 1) * gap / 2;
  for (int i = 0; i < n; i++) {
    graphics_context_set_fill_color(ctx, i == active ? on : off);
    graphics_fill_circle(ctx, GPoint(x0 + i * gap, y), (i == active ? 4 : 3) - (large ? 0 : 1));
  }
}

// Route track: solid flown part, dotted remainder, a bead at the plane's position.
void draw_track(GContext *ctx, const Theme *t, int y, int pct, GColor c) {
  bool large = t->w >= 200;
  int x0 = X(t, 56), x1 = X(t, 204);
  int bx = x0 + (x1 - x0) * pct / 100;
  int bead = large ? 10 : 7, end = large ? 5 : 4;
  GColor faint = PBL_IF_COLOR_ELSE(GColorLightGray, GColorBlack);
  graphics_context_set_fill_color(ctx, faint);
  for (int x = bx + bead + 2; x < x1 - end - 2; x += large ? 8 : 6) {
    graphics_fill_circle(ctx, GPoint(x, y), large ? 2 : 1);
  }
  if (bx > x0) {
    graphics_context_set_stroke_color(ctx, c);
    graphics_context_set_stroke_width(ctx, large ? 5 : 3);
    graphics_draw_line(ctx, GPoint(x0, y), GPoint(bx, y));
  }
  graphics_context_set_fill_color(ctx, c);
  graphics_fill_circle(ctx, GPoint(x0, y), end);
  if (pct >= 100) {
    graphics_fill_circle(ctx, GPoint(x1, y), end);
  } else {
    graphics_context_set_stroke_color(ctx, faint);
    graphics_context_set_stroke_width(ctx, 2);
    graphics_draw_circle(ctx, GPoint(x1, y), end);
  }
  graphics_context_set_fill_color(ctx, GColorBlack);
  graphics_fill_circle(ctx, GPoint(bx, y), bead);
  graphics_context_set_fill_color(ctx, GColorWhite);
  graphics_fill_circle(ctx, GPoint(bx, y), bead - 2);
  graphics_context_set_fill_color(ctx, c);
  graphics_fill_circle(ctx, GPoint(bx, y), bead / 2 - 1);
}

void draw_hairline(GContext *ctx, const Theme *t, int y, int margin) {
  int hw = half_width(t, y, margin);
  graphics_context_set_stroke_color(ctx, PBL_IF_COLOR_ELSE(GColorLightGray, GColorBlack));
  graphics_context_set_stroke_width(ctx, 1);
  graphics_draw_line(ctx, GPoint(t->c.x - hw, y), GPoint(t->c.x + hw, y));
}

void draw_row(GContext *ctx, const Theme *t, int y, int margin, const char *label,
              const char *value) {
  bool large = t->w >= 200;
  int hw = half_width(t, y + (large ? 14 : 10), margin);
  GColor dim = PBL_IF_COLOR_ELSE(GColorDarkGray, GColorBlack);
  draw_text_in(ctx, label, t->small, GRect(t->c.x - hw, y + (large ? 3 : 2), hw, 24),
               GTextAlignmentLeft, dim);
  draw_text_in(ctx, value, t->medium, GRect(t->c.x - hw / 2, y - (large ? 2 : 1), hw * 3 / 2, 30),
               GTextAlignmentRight, GColorBlack);
}

// Seat letters on LECO's grid: a 20x29 cell, 6px strokes, bars at rows 0 / 11 / 23,
// square corners. Blocks are {x, y, w, h} in that grid and scale with the font.
typedef struct {
  int8_t x, y, w, h;
} Blk;
#define END {0, 0, 0, 0}
static const Blk L_A[] = {{0, 0, 6, 29}, {14, 0, 6, 29}, {0, 0, 20, 6}, {0, 11, 20, 6}, END};
static const Blk L_B[] = {{0, 0, 6, 29}, {0, 0, 14, 6}, {0, 11, 14, 6}, {0, 23, 14, 6},
                          {14, 4, 6, 9}, {14, 15, 6, 10}, END};
static const Blk L_C[] = {{0, 0, 6, 29}, {0, 0, 20, 6}, {0, 23, 20, 6}, END};
static const Blk L_D[] = {{0, 0, 6, 29}, {0, 0, 14, 6}, {0, 23, 14, 6}, {14, 4, 6, 21}, END};
static const Blk L_E[] = {{0, 0, 6, 29}, {0, 0, 20, 6}, {0, 11, 16, 6}, {0, 23, 20, 6}, END};
static const Blk L_F[] = {{0, 0, 6, 29}, {0, 0, 20, 6}, {0, 11, 16, 6}, END};
static const Blk L_G[] = {{0, 0, 6, 29}, {0, 0, 20, 6}, {0, 23, 20, 6}, {14, 11, 6, 18},
                          {10, 11, 10, 6}, END};
static const Blk L_H[] = {{0, 0, 6, 29}, {14, 0, 6, 29}, {0, 11, 20, 6}, END};
static const Blk L_I[] = {{7, 0, 6, 29}, {2, 0, 16, 6}, {2, 23, 16, 6}, END};
static const Blk L_J[] = {{14, 0, 6, 29}, {0, 23, 20, 6}, {0, 17, 6, 12}, END};
static const Blk L_K[] = {{0, 0, 6, 29}, {0, 11, 13, 6}, {14, 0, 6, 7}, {9, 5, 7, 8},
                          {9, 16, 7, 8}, {14, 22, 6, 7}, END};
static const Blk L_L[] = {{0, 0, 6, 29}, {0, 23, 20, 6}, END};
static const Blk *const LETTERS[] = {L_A, L_B, L_C, L_D, L_E, L_F,
                                     L_G, L_H, L_I, L_J, L_K, L_L};

static int sc(const Theme *t, int v) { return (v * t->num_cap + 14) / 29; }

void draw_big(GContext *ctx, const Theme *t, const char *s, int y, GColor c) {
  char num[12];
  size_t n = 0;
  while (s[n] && ((s[n] >= '0' && s[n] <= '9') || s[n] == ':') && n < sizeof(num) - 1) {
    num[n] = s[n];
    n++;
  }
  num[n] = 0;
  char letter = s[n];
  bool drawn = letter >= 'A' && letter <= 'L';
  if (!n || (letter && !drawn)) {  // not something LECO can show
    draw_text(ctx, t, s, t->large, y + t->num_top - 6, 34, c);
    return;
  }
  int dw = text_w(num, t->num);
  int ink = dw - sc(t, 3);  // LECO's measured width includes 3px of trailing space
  int total = drawn ? ink + sc(t, 6) + sc(t, 20) : dw;
  int x = t->c.x - total / 2;
  draw_text_in(ctx, num, t->num, GRect(x, y, dw + 4, t->num_h), GTextAlignmentLeft, c);
  if (!drawn) return;
  int lx = x + ink + sc(t, 6), ly = y + t->num_top;
  graphics_context_set_fill_color(ctx, c);
  for (const Blk *b = LETTERS[letter - 'A']; b->w; b++) {
    int x0 = sc(t, b->x), y0 = sc(t, b->y);
    graphics_fill_rect(ctx, GRect(lx + x0, ly + y0, sc(t, b->x + b->w) - x0,
                                  sc(t, b->y + b->h) - y0), 0, GCornerNone);
  }
}

// ---- icons ------------------------------------------------------------------------

void draw_hero_plane(GContext *ctx, const Theme *t, int cy) {
  bool large = t->w >= 200;
  glyph_draw(ctx, large ? GLYPH_ID_PLANE_LARGE : GLYPH_ID_PLANE, GPoint(t->c.x, cy),
             large ? 50 : 25, 0, GColorWhite);
}

void draw_weather_icon(GContext *ctx, GPoint c, int size, uint8_t icon, bool day) {
  GlyphId id;
  switch (icon) {
    case WX_CLEAR: id = day ? GLYPH_ID_SUN : GLYPH_ID_MOON; break;
    case WX_PARTLY: id = day ? GLYPH_ID_PARTLY : GLYPH_ID_CLOUDY; break;
    case WX_FOG: id = GLYPH_ID_FOG; break;
    case WX_RAIN: id = GLYPH_ID_RAIN; break;
    case WX_SNOW: id = GLYPH_ID_SNOW; break;
    case WX_STORM: id = GLYPH_ID_HEAVY_RAIN; break;
    case WX_CLOUDY: id = GLYPH_ID_CLOUDY; break;
    default: return;
  }
  glyph_draw(ctx, id, c, size, 0, GColorWhite);
}

const char *weather_label(uint8_t icon) {
  switch (icon) {
    case WX_CLEAR: return "Clear";
    case WX_PARTLY: return "Partly cloudy";
    case WX_CLOUDY: return "Cloudy";
    case WX_FOG: return "Fog";
    case WX_RAIN: return "Rain";
    case WX_SNOW: return "Snow";
    case WX_STORM: return "Storms";
    default: return "";
  }
}

// Weather icon then "12° Seattle", centred.
void draw_weather_line(GContext *ctx, const Theme *t, const Flight *f, int y) {
  if (f->wx_icon == WX_NONE) return;
  char text[32];
  snprintf(text, sizeof(text), "%d\xc2\xb0 %s", f->wx_temp, f->city[0] ? f->city : f->dest);
  bool large = t->w >= 200;
  int icon = large ? 25 : 18, gap = 4;
  int tw = text_w(text, t->small);
  int max = half_width(t, y + 12, 8) * 2 - icon - gap;
  if (tw > max) tw = max;
  int x = t->c.x - (icon + gap + tw) / 2;
  draw_weather_icon(ctx, GPoint(x + icon / 2, y + (large ? 12 : 10)), icon, f->wx_icon,
                    f->wx_day);
  draw_text_in(ctx, text, t->small, GRect(x + icon + gap, y, tw + 4, 24), GTextAlignmentLeft,
               GColorBlack);
}
