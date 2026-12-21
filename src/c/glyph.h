#pragma once
#include <pebble.h>

// Straight-line glyphs in Pebble's timeline icon style: flat fill, black outline.
enum { FILL_NONE = 0, FILL_WHITE, FILL_BLACK };

typedef struct {
  uint8_t start;   // first point in the glyph's point table
  uint8_t count;
  bool closed;
  uint8_t fill;    // FILL_*
  uint8_t width4;  // stroke width in quarter pixels
} GlyphShape;

typedef struct {
  const GPoint *pts;   // quarter pixels, relative to the glyph centre
  const GlyphShape *shapes;
  uint8_t num_shapes;
  uint8_t size4;       // design size in quarter pixels (25px -> 100)
} Glyph;

typedef enum {
  GLYPH_ID_PLANE,
  GLYPH_ID_PLANE_LARGE,  // 50x50 artwork, for the denser Round 2 / Time 2 screens
  GLYPH_ID_SUN,
  GLYPH_ID_MOON,
  GLYPH_ID_PARTLY,
  GLYPH_ID_CLOUDY,
  GLYPH_ID_FOG,
  GLYPH_ID_RAIN,
  GLYPH_ID_HEAVY_RAIN,
  GLYPH_ID_SNOW,
} GlyphId;

// size: rendered size in pixels; angle: TRIG angle, clockwise, around the centre.
// fill colours FILL_WHITE areas (white keeps Pebble's look); outlines are black.
void glyph_draw(GContext *ctx, GlyphId id, GPoint centre, int size, int32_t angle, GColor fill);
