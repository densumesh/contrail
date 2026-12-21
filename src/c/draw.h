#pragma once
#include <pebble.h>
#include "data.h"

typedef struct {
  GFont small;
  GFont small_bold;
  GFont main;
  GFont big;
  int r;  // radius of the drawing circle
  GPoint c;
} Theme;

Theme theme_for(GRect bounds);
int ty(const Theme *t, int offset);  // y position scaled from a 130px radius

void fmt_time(time_t t, time_t now, char *buf, size_t n);
void fmt_duration(int32_t secs, char *buf, size_t n);
void fmt_ago(time_t t, time_t now, char *buf, size_t n);

GColor status_color(FlightStatus st);
GColor status_text_color(FlightStatus st);
const char *status_label(FlightStatus st);

void draw_text_c(GContext *ctx, const Theme *t, const char *s, GFont font, int y, int h);
void draw_pill(GContext *ctx, const Theme *t, const char *s, int y, GColor bg, GColor fg);
void draw_route(GContext *ctx, const char *orig, const char *dest, GFont font, int cx, int y,
                int h, GColor color);
void draw_ring(GContext *ctx, GRect bounds, int32_t permille, GColor color, bool plane);
void draw_page_dots(GContext *ctx, const Theme *t, int y, int count, int active);

// Icons drawn from primitives, so they scale and recolour on every platform.
// heading: TRIG angle, 0 = pointing up, clockwise.
void draw_plane(GContext *ctx, GPoint at, int32_t heading, int size);
void draw_weather_icon(GContext *ctx, GPoint c, int size, uint8_t icon, bool day);
const char *weather_label(uint8_t icon);
// Icon + text centred on the screen at y.
void draw_weather_line(GContext *ctx, const Theme *t, const Flight *f, int y, bool with_label);
void draw_hero_plane(GContext *ctx, const Theme *t, int cy);
void draw_deinit(void);
