#include "draw.h"
#include "glyph.h"

#define RING_THICKNESS 8

Theme theme_for(GRect bounds) {
  Theme t;
  int w = bounds.size.w, h = bounds.size.h;
  t.r = (w < h ? w : h) / 2;
  t.c = GPoint(bounds.origin.x + w / 2, bounds.origin.y + h / 2);
  bool large = t.r >= 110;
  t.small = fonts_get_system_font(large ? FONT_KEY_GOTHIC_18 : FONT_KEY_GOTHIC_14);
  t.small_bold = fonts_get_system_font(large ? FONT_KEY_GOTHIC_18_BOLD : FONT_KEY_GOTHIC_14_BOLD);
  t.main = fonts_get_system_font(large ? FONT_KEY_GOTHIC_24_BOLD : FONT_KEY_GOTHIC_18_BOLD);
  t.big = fonts_get_system_font(large ? FONT_KEY_GOTHIC_28_BOLD : FONT_KEY_GOTHIC_24_BOLD);
  return t;
}

int ty(const Theme *t, int offset) {
  return t->c.y + offset * t->r / 130;
}

// ---- formatting ---------------------------------------------------------------

static bool same_day(time_t a, time_t b) {
  struct tm ta = *localtime(&a);
  struct tm *tb = localtime(&b);
  return ta.tm_yday == tb->tm_yday && ta.tm_year == tb->tm_year;
}

void fmt_time(time_t t, time_t now, char *buf, size_t n) {
  struct tm *tm = localtime(&t);
  char clock[8];
  if (clock_is_24h_style()) {
    snprintf(clock, sizeof(clock), "%02d:%02d", tm->tm_hour, tm->tm_min);
  } else {
    int h = tm->tm_hour % 12;
    snprintf(clock, sizeof(clock), "%d:%02d%c", h ? h : 12, tm->tm_min,
             tm->tm_hour < 12 ? 'a' : 'p');
  }
  if (same_day(t, now)) {
    snprintf(buf, n, "%s", clock);
  } else {
    char day[4];
    strftime(day, sizeof(day), "%a", tm);
    snprintf(buf, n, "%s %s", day, clock);
  }
}

void fmt_duration(int32_t secs, char *buf, size_t n) {
  if (secs < 0) secs = 0;
  int32_t m = (secs + 59) / 60;
  if (m < 60) {
    snprintf(buf, n, "%dm", (int)m);
  } else if (m < 24 * 60) {
    snprintf(buf, n, "%dh %02dm", (int)(m / 60), (int)(m % 60));
  } else {
    snprintf(buf, n, "%dd %dh", (int)(m / 1440), (int)((m % 1440) / 60));
  }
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

// ---- status -------------------------------------------------------------------

GColor status_color(FlightStatus st) {
#ifdef PBL_COLOR
  switch (st) {
    case ST_SCHEDULED:
    case ST_BOARDING: return GColorJaegerGreen;
    case ST_DELAYED: return GColorChromeYellow;
    case ST_DEPARTED: return GColorBlueMoon;
    case ST_LANDED: return GColorDarkGray;
    case ST_CANCELLED:
    case ST_DIVERTED: return GColorRed;
    default: return GColorLightGray;
  }
#else
  return GColorBlack;
#endif
}

GColor status_text_color(FlightStatus st) {
#ifdef PBL_COLOR
  if (st == ST_DELAYED || st == ST_UNKNOWN) return GColorBlack;
#endif
  return GColorWhite;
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

// ---- drawing ------------------------------------------------------------------

void draw_text_c(GContext *ctx, const Theme *t, const char *s, GFont font, int y, int h) {
  // Narrow the box toward the top and bottom of the circle so text never
  // runs into the curved edge.
  int dy = y + h / 2 - t->c.y;
  if (dy < 0) dy = -dy;
  int half = t->r - 20;
  int64_t sq = (int64_t)half * half - (int64_t)dy * dy;
  int hw = half;
  if (sq > 0) {
    int x = 0;
    while ((int64_t)(x + 1) * (x + 1) <= sq) x++;
    hw = x;
  }
  if (hw < 40) hw = 40;
  graphics_draw_text(ctx, s, font, GRect(t->c.x - hw, y, hw * 2, h),
                     GTextOverflowModeTrailingEllipsis, GTextAlignmentCenter, NULL);
}

void draw_pill(GContext *ctx, const Theme *t, const char *s, int y, GColor bg, GColor fg) {
  GSize sz = graphics_text_layout_get_content_size(s, t->small_bold, GRect(0, 0, 200, 30),
                                                   GTextOverflowModeTrailingEllipsis,
                                                   GTextAlignmentCenter);
  int h = sz.h + 6;
  int w = sz.w + 20;
  GRect r = GRect(t->c.x - w / 2, y, w, h);
  graphics_context_set_fill_color(ctx, bg);
  graphics_fill_rect(ctx, r, h / 2, GCornersAll);
  graphics_context_set_text_color(ctx, fg);
  graphics_draw_text(ctx, s, t->small_bold, GRect(r.origin.x, y - 1, w, h),
                     GTextOverflowModeTrailingEllipsis, GTextAlignmentCenter, NULL);
}

void draw_route(GContext *ctx, const char *orig, const char *dest, GFont font, int cx, int y,
                int h, GColor color) {
  const int gap = 16;
  graphics_context_set_text_color(ctx, color);
  graphics_draw_text(ctx, orig, font, GRect(cx - gap - 90, y, 90, h),
                     GTextOverflowModeFill, GTextAlignmentRight, NULL);
  graphics_draw_text(ctx, dest, font, GRect(cx + gap, y, 90, h), GTextOverflowModeFill,
                     GTextAlignmentLeft, NULL);
  // Arrow in the glyph style: 2px strokes, only horizontal and 45 degree lines.
  int ay = y + h * 3 / 5;
  graphics_context_set_stroke_color(ctx, color);
  graphics_context_set_stroke_width(ctx, 3);
  graphics_draw_line(ctx, GPoint(cx - gap + 6, ay), GPoint(cx + gap - 6, ay));
  graphics_draw_line(ctx, GPoint(cx + gap - 6, ay), GPoint(cx + gap - 11, ay - 5));
  graphics_draw_line(ctx, GPoint(cx + gap - 6, ay), GPoint(cx + gap - 11, ay + 5));
  graphics_context_set_stroke_width(ctx, 1);
}

void draw_ring(GContext *ctx, GRect bounds, int32_t permille, GColor color, bool plane) {
  int w = bounds.size.w, h = bounds.size.h;
  int d = (w < h ? w : h) - 6;
  GRect r = GRect(bounds.origin.x + (w - d) / 2, bounds.origin.y + (h - d) / 2, d, d);
  graphics_context_set_fill_color(ctx, PBL_IF_COLOR_ELSE(GColorLightGray, GColorBlack));
#ifdef PBL_COLOR
  graphics_fill_radial(ctx, r, GOvalScaleModeFitCircle, RING_THICKNESS, 0, TRIG_MAX_ANGLE);
#else
  graphics_fill_radial(ctx, r, GOvalScaleModeFitCircle, 2, 0, TRIG_MAX_ANGLE);
#endif
  if (permille < 0) permille = 0;
  if (permille > 1000) permille = 1000;
  int32_t end = TRIG_MAX_ANGLE * permille / 1000;
  if (end > 0) {
    graphics_context_set_fill_color(ctx, color);
    graphics_fill_radial(ctx, r, GOvalScaleModeFitCircle, RING_THICKNESS, 0, end);
  }
  if (plane) {
    // A bead rides the end of the arc: black outline, white ring, status-coloured core.
    GRect mid = grect_inset(r, GEdgeInsets(RING_THICKNESS / 2));
    GPoint p = gpoint_from_polar(mid, GOvalScaleModeFitCircle, end);
    graphics_context_set_fill_color(ctx, GColorBlack);
    graphics_fill_circle(ctx, p, 11);
    graphics_context_set_fill_color(ctx, GColorWhite);
    graphics_fill_circle(ctx, p, 8);
    graphics_context_set_fill_color(ctx, PBL_IF_COLOR_ELSE(color, GColorBlack));
    graphics_fill_circle(ctx, p, 5);
  }
}

void draw_page_dots(GContext *ctx, const Theme *t, int y, int count, int active) {
  if (count < 2) return;
  const int step = 12;
  int x0 = t->c.x - (count - 1) * step / 2;
  for (int i = 0; i < count; i++) {
    graphics_context_set_fill_color(
        ctx, i == active ? GColorBlack : PBL_IF_COLOR_ELSE(GColorLightGray, GColorBlack));
    if (i == active) graphics_fill_circle(ctx, GPoint(x0 + i * step, y), 3);
    else {
#ifdef PBL_COLOR
      graphics_fill_circle(ctx, GPoint(x0 + i * step, y), 3);
#else
      graphics_context_set_stroke_color(ctx, GColorBlack);
      graphics_draw_circle(ctx, GPoint(x0 + i * step, y), 2);
#endif
    }
  }
}

// ---- icons ----------------------------------------------------------------------
// Pebble's own timeline glyphs (see glyph.c): white fill, black outline.

void draw_plane(GContext *ctx, GPoint at, int32_t heading, int size) {
  // The glyph points right (heading 90 degrees).
  glyph_draw(ctx, GLYPH_ID_PLANE, at, size, heading - DEG_TO_TRIGANGLE(90), GColorWhite);
}

void draw_hero_plane(GContext *ctx, const Theme *t, int cy) {
  // 50px artwork on the high-density screens, the 25px original on older ones.
  bool large = t->r >= 100;
  glyph_draw(ctx, large ? GLYPH_ID_PLANE_LARGE : GLYPH_ID_PLANE, GPoint(t->c.x, cy),
             large ? 50 : 25, 0, GColorWhite);
}

void draw_deinit(void) {}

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

void draw_weather_line(GContext *ctx, const Theme *t, const Flight *f, int y, bool with_label) {
  if (f->wx_icon == WX_NONE) return;
  char text[40];
  const char *place = f->city[0] ? f->city : f->dest;
  if (with_label) snprintf(text, sizeof(text), "%d° %s", f->wx_temp, weather_label(f->wx_icon));
  else snprintf(text, sizeof(text), "%d° %s", f->wx_temp, place);
  GFont font = t->small_bold;
  GSize sz = graphics_text_layout_get_content_size(text, font, GRect(0, 0, 180, 24),
                                                   GTextOverflowModeTrailingEllipsis,
                                                   GTextAlignmentLeft);
  int icon = t->r >= 110 ? 25 : 18;
  int total = icon + 6 + sz.w;
  int x = t->c.x - total / 2;
  draw_weather_icon(ctx, GPoint(x + icon / 2, y + 12), icon, f->wx_icon, f->wx_day);
  graphics_context_set_text_color(ctx, GColorBlack);
  graphics_draw_text(ctx, text, font, GRect(x + icon + 6, y, sz.w + 4, 24),
                     GTextOverflowModeTrailingEllipsis, GTextAlignmentLeft, NULL);
}
