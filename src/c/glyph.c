#include "glyph.h"
#include "glyph_data.h"

#define MAX_SHAPE_POINTS 16

static const Glyph *lookup(GlyphId id) {
  switch (id) {
    case GLYPH_ID_PLANE: return &GLYPH_PLANE;
    case GLYPH_ID_PLANE_LARGE: return &GLYPH_PLANE50;
    case GLYPH_ID_SUN: return &GLYPH_SUN;
    case GLYPH_ID_MOON: return &GLYPH_MOON;
    case GLYPH_ID_PARTLY: return &GLYPH_PARTLY;
    case GLYPH_ID_CLOUDY: return &GLYPH_CLOUDY;
    case GLYPH_ID_FOG: return &GLYPH_GENERIC;
    case GLYPH_ID_RAIN: return &GLYPH_RAIN;
    case GLYPH_ID_HEAVY_RAIN: return &GLYPH_HEAVY_RAIN;
    case GLYPH_ID_SNOW: return &GLYPH_SNOW;
  }
  return &GLYPH_CLOUDY;
}

static int div_round(int32_t a, int32_t b) {
  return a >= 0 ? (a + b / 2) / b : -((-a + b / 2) / b);
}

static int div_floor(int32_t a, int32_t b) {
  return a >= 0 ? a / b : -((-a + b - 1) / b);
}

void glyph_draw(GContext *ctx, GlyphId id, GPoint centre, int size, int32_t angle, GColor fill) {
  const Glyph *g = lookup(id);
  int32_t s = sin_lookup(angle), c = cos_lookup(angle);
  GPoint pts[MAX_SHAPE_POINTS];
  int left = centre.x - size / 2, top = centre.y - size / 2;

  for (int k = 0; k < g->num_shapes; k++) {
    const GlyphShape *sh = &g->shapes[k];
    int n = sh->count > MAX_SHAPE_POINTS ? MAX_SHAPE_POINTS : sh->count;
    for (int i = 0; i < n; i++) {
      GPoint p = g->pts[sh->start + i];
      int32_t x = (p.x * c - p.y * s) / TRIG_MAX_RATIO;
      int32_t y = (p.x * s + p.y * c) / TRIG_MAX_RATIO;
      // Measure from the top-left corner, as the artwork's pixel grid does, so
      // whole-pixel points land exactly on pixels at the native size.
      pts[i] = GPoint(left + div_floor((x + g->size4 / 2) * size, g->size4),
                      top + div_floor((y + g->size4 / 2) * size, g->size4));
    }
    if (sh->closed && sh->fill != FILL_NONE && n > 2) {
      GPath path = {.num_points = n, .points = pts, .rotation = 0, .offset = GPointZero};
      graphics_context_set_fill_color(ctx, sh->fill == FILL_BLACK ? GColorBlack : fill);
      gpath_draw_filled(ctx, &path);
    }
    int w = div_round(sh->width4 * size, g->size4);
    graphics_context_set_stroke_color(ctx, GColorBlack);
    graphics_context_set_stroke_width(ctx, w < 1 ? 1 : w);
    for (int i = 0; i + 1 < n; i++) graphics_draw_line(ctx, pts[i], pts[i + 1]);
    if (sh->closed && n > 2) graphics_draw_line(ctx, pts[n - 1], pts[0]);
  }
  graphics_context_set_stroke_width(ctx, 1);
}
