#pragma once
#include <pebble.h>
#include "data.h"

// Layouts are designed on the Round 2's 260x260 screen and scaled to the others.
typedef struct {
  int w, h;
  bool round;
  GPoint c;
  GFont small, small_bold, medium, large, num;
  int num_h;    // text box height for the number font
  int num_top;  // first row of a digit below the text box top
  int num_cap;  // digit height in pixels
} Theme;

Theme theme_for(GRect bounds);
int X(const Theme *t, int v);  // scale an x position from the 260px design
int Y(const Theme *t, int v);  // scale a y position from the 260px design
// Usable half-width at row y, keeping `margin` px off the edge.
int half_width(const Theme *t, int y, int margin);

// A coloured header band and the colours that go on it.
typedef struct {
  GColor bg, fg, dim;
} Band;

Band band_for_status(FlightStatus st);
Band band_arrival(void);
Band band_aircraft(void);
GColor accent_for_status(FlightStatus st);  // track colour on white

void fmt_clock(time_t t, char *buf, size_t n, bool suffix);  // "20:42" / "8:42" (+"p")
void fmt_hm(int32_t secs, char *buf, size_t n);              // "1:25"
void fmt_duration(int32_t secs, char *buf, size_t n);        // "1h 25m"
void fmt_ago(time_t t, time_t now, char *buf, size_t n);     // "Synced 4m ago"
void day_label(time_t t, time_t now, char *buf, size_t n);   // "Today", "Jan 3"
const char *status_label(FlightStatus st);

void draw_text(GContext *ctx, const Theme *t, const char *s, GFont font, int y, int h,
               GColor c);
void draw_text_in(GContext *ctx, const char *s, GFont font, GRect r, GTextAlignment a,
                  GColor c);
void draw_route(GContext *ctx, const Theme *t, const char *a, const char *b, GFont font,
                int y, int h, GColor c);
// Header band; `wipe` (0..ANIMATION_NORMALIZED_MAX) reveals `band` over `under`.
void draw_band(GContext *ctx, const Theme *t, int h, GColor band, GColor under, int32_t wipe);
void draw_dots(GContext *ctx, const Theme *t, int y, int n, int active, GColor on, GColor off);
void draw_track(GContext *ctx, const Theme *t, int y, int pct, GColor c);
void draw_hairline(GContext *ctx, const Theme *t, int y, int margin);
void draw_row(GContext *ctx, const Theme *t, int y, int margin, const char *label,
              const char *value);
// Big numbers in LECO; a trailing seat letter (A-L) is drawn to match.
void draw_big(GContext *ctx, const Theme *t, const char *s, int y, GColor c);

void draw_weather_icon(GContext *ctx, GPoint c, int size, uint8_t icon, bool day);
const char *weather_label(uint8_t icon);
void draw_weather_line(GContext *ctx, const Theme *t, const Flight *f, int y);
void draw_hero_plane(GContext *ctx, const Theme *t, int cy);
