// Contrail: your Flighty trips on a Pebble.
//
// Window stack:  Trips (root)  ->  flight (4 pages: Overview, Departure, Arrival, Aircraft)
//                Select in a flight opens the actions menu; Back returns to Trips.

#include <pebble.h>
#include "data.h"
#include "draw.h"

#if PBL_API_EXISTS(tap_recognizer_create)
#define TOUCH_SUPPORTED 1
#else
#define TOUCH_SUPPORTED 0
#endif

#define PAGES 4
#define STALE_AFTER (15 * 60)

static Window *s_list_win, *s_flight_win, *s_action_win;
static MenuLayer *s_list_menu, *s_action_menu;
static Layer *s_empty_layer, *s_flight_layer;
static int s_cur;          // flight shown in the flight window
static char s_cur_id[24];  // keeps the selection across re-syncs
static int s_page;
static AppTimer *s_toast_timer;

static Flight *cur_flight(void) {
  if (g_count == 0) return NULL;
  if (s_cur >= g_count) s_cur = g_count - 1;
  if (s_cur < 0) s_cur = 0;
  return &g_flights[s_cur];
}

static void set_cur(int i) {
  s_cur = i;
  Flight *f = cur_flight();
  strncpy(s_cur_id, f ? f->id : "", sizeof(s_cur_id) - 1);
}

static void redraw_all(void) {
  if (s_flight_layer) layer_mark_dirty(s_flight_layer);
  if (s_empty_layer) {
    layer_set_hidden(s_empty_layer, g_count > 0);
    layer_mark_dirty(s_empty_layer);
  }
  if (s_list_menu) {
    layer_set_hidden(menu_layer_get_layer(s_list_menu), g_count == 0);
    menu_layer_reload_data(s_list_menu);
  }
  if (s_action_menu) menu_layer_reload_data(s_action_menu);
}

static void toast_timer_cb(void *ctx) {
  s_toast_timer = NULL;
  redraw_all();
}

static void on_data_changed(void) {
  // Follow the same flight through a re-sync even if its position changed.
  int keep = -1;
  for (int i = 0; i < g_count; i++) {
    if (strcmp(g_flights[i].id, s_cur_id) == 0) keep = i;
  }
  set_cur(keep >= 0 ? keep : data_next_index(time(NULL)));
  if (g_toast_until > time(NULL)) {
    if (s_toast_timer) app_timer_cancel(s_toast_timer);
    s_toast_timer = app_timer_register((g_toast_until - time(NULL)) * 1000 + 100,
                                       toast_timer_cb, NULL);
  }
  redraw_all();
}

static void open_actions(void);

// ---- band wipe ------------------------------------------------------------------
// When a flight opens or the page changes, the new band colour wipes across the old.

static Animation *s_wipe_anim;
static int32_t s_wipe = ANIMATION_NORMALIZED_MAX;
static GColor s_prev_band;
static GColor s_last_band;

static void wipe_update(Animation *a, const AnimationProgress p) {
  s_wipe = p;
  if (s_flight_layer) layer_mark_dirty(s_flight_layer);
}

static void wipe_teardown(Animation *a) {
  s_wipe_anim = NULL;
  s_wipe = ANIMATION_NORMALIZED_MAX;
  if (s_flight_layer) layer_mark_dirty(s_flight_layer);
}

static const AnimationImplementation s_wipe_impl = {
  .update = wipe_update,
  .teardown = wipe_teardown,
};

static void start_wipe(GColor from) {
  if (s_wipe_anim) animation_unschedule(s_wipe_anim);
  s_prev_band = from;
  s_wipe = 0;
  s_wipe_anim = animation_create();
  animation_set_duration(s_wipe_anim, 260);
  animation_set_curve(s_wipe_anim, AnimationCurveEaseOut);
  animation_set_implementation(s_wipe_anim, &s_wipe_impl);
  animation_schedule(s_wipe_anim);
}

// ---- flight pages ---------------------------------------------------------------

typedef struct {
  GContext *ctx;
  const Theme *t;
  Band band;
} Page;

static GColor dim_text(void) { return PBL_IF_COLOR_ELSE(GColorDarkGray, GColorBlack); }

// Band with page dots and three lines: label, headline (a route or a word), detail.
static void header(Page *p, int h, const char *top, const char *orig, const char *dest,
                   const char *head, const char *bot) {
  const Theme *t = p->t;
  bool large = t->w >= 200;
  s_last_band = p->band.bg;
  draw_band(p->ctx, t, Y(t, h), p->band.bg, s_prev_band, s_wipe);
  draw_dots(p->ctx, t, Y(t, 14), PAGES, s_page, p->band.fg, p->band.dim);
  draw_text(p->ctx, t, top, t->small, Y(t, 22), 22, p->band.fg);
  if (orig) draw_route(p->ctx, t, orig, dest, t->large, Y(t, 38), large ? 34 : 28, p->band.fg);
  else draw_text(p->ctx, t, head, t->large, Y(t, 38), large ? 34 : 28, p->band.fg);
  draw_text(p->ctx, t, bot, t->small, Y(t, h - 28), 22, p->band.fg);
}

static void page_overview(Page *p, Flight *f, FlightStatus st, time_t now) {
  const Theme *t = p->t;
  time_t dep = flight_dep(f), arr = flight_arr(f);
  char top[32], sub[40], a[16], b[16], label[20], big[12];

  // Band: status, route, flight number with the gate that matters now.
  if (st == ST_DELAYED) {
    fmt_duration(f->dep_est - f->dep_sched, a, sizeof(a));
    snprintf(top, sizeof(top), "Delayed %s", a);
  } else {
    snprintf(top, sizeof(top), "%s", status_label(st));
  }
  if (st == ST_DEPARTED && f->arr_gate[0]) {
    snprintf(sub, sizeof(sub), "%s \xc2\xb7 Gate %s", f->number, f->arr_gate);
  } else if (st == ST_LANDED && f->belt[0]) {
    snprintf(sub, sizeof(sub), "%s \xc2\xb7 Belt %s", f->number, f->belt);
  } else if (st != ST_DEPARTED && st != ST_LANDED && f->dep_gate[0]) {
    snprintf(sub, sizeof(sub), "%s \xc2\xb7 Gate %s", f->number, f->dep_gate);
  } else {
    day_label(f->dep_sched, now, a, sizeof(a));
    snprintf(sub, sizeof(sub), "%s \xc2\xb7 %s", f->number, a);
  }
  header(p, 104, top, f->orig, f->dest, NULL, sub);

  if (st == ST_CANCELLED || st == ST_DIVERTED) {
    draw_text(p->ctx, t, "Check with your airline", t->medium, Y(t, 150), 60, GColorBlack);
    return;
  }

  // Track with the endpoint times.
  int pct = 0;
  if (st == ST_LANDED) pct = 100;
  else if (st == ST_DEPARTED && arr > dep) pct = (int)((now - dep) * 100 / (arr - dep));
  if (pct < 0) pct = 0;
  if (pct > 100) pct = 100;
  draw_track(p->ctx, t, Y(t, 124), pct, accent_for_status(st));
  fmt_clock(dep, a, sizeof(a), true);
  fmt_clock(arr, b, sizeof(b), true);
  draw_text_in(p->ctx, a, t->small_bold, GRect(X(t, 56) - 40, Y(t, 134), 80, 22),
               GTextAlignmentCenter, GColorBlack);
  draw_text_in(p->ctx, b, t->small_bold, GRect(X(t, 204) - 40, Y(t, 134), 80, 22),
               GTextAlignmentCenter, GColorBlack);

  // The countdown that matters now.
  int32_t to_dep = dep - now;
  if (st == ST_LANDED) {
    snprintf(label, sizeof(label), "Landed at");
    fmt_clock(arr, big, sizeof(big), false);
  } else if (st == ST_DEPARTED) {
    snprintf(label, sizeof(label), "Lands in");
    fmt_hm(arr - now, big, sizeof(big));
  } else if (to_dep >= 24 * 3600) {
    snprintf(label, sizeof(label), "Days to go");
    snprintf(big, sizeof(big), "%d", (int)(to_dep / (24 * 3600)));
  } else if (to_dep > BOARDING_LEAD && st != ST_BOARDING) {
    snprintf(label, sizeof(label), "Boards in");
    fmt_hm(to_dep - BOARDING_LEAD, big, sizeof(big));
  } else {
    snprintf(label, sizeof(label), "Departs in");
    fmt_hm(to_dep, big, sizeof(big));
  }
  draw_text(p->ctx, t, label, t->small, Y(t, 154), 22, dim_text());
  draw_big(p->ctx, t, big, Y(t, 170), GColorBlack);

  // Bottom line: a toast, sync progress, stale data, or the weather.
  char line[48] = "";
  if (g_toast_until > now) {
    snprintf(line, sizeof(line), "%s", g_toast);
  } else if (g_syncing) {
    snprintf(line, sizeof(line), "Syncing\xe2\x80\xa6");
  } else if (f->live && st != ST_LANDED && g_sync_time && now - g_sync_time > STALE_AFTER) {
    int32_t m = (now - g_sync_time) / 60;
    if (m < 60) snprintf(line, sizeof(line), "Updated %dm ago", (int)m);
    else snprintf(line, sizeof(line), "Updated %dh ago", (int)(m / 60));
  }
  if (line[0]) draw_text(p->ctx, t, line, t->small, Y(t, 218), 22, dim_text());
  else draw_weather_line(p->ctx, t, f, Y(t, 218));
}

// Body of the Departure / Arrival / Aircraft pages: a big value with a caption, then
// up to two label/value rows.
static void detail_body(Page *p, const char *big, GColor big_c, const char *caption,
                        const char *l1, const char *v1, const char *l2, const char *v2) {
  const Theme *t = p->t;
  draw_big(p->ctx, t, big, Y(t, 104), big_c);
  draw_text(p->ctx, t, caption, t->small, Y(t, 150), 22, dim_text());
  draw_hairline(p->ctx, t, Y(t, 178), 18);
  if (l1) draw_row(p->ctx, t, Y(t, 182), 20, l1, v1);
  if (l2) {
    draw_hairline(p->ctx, t, Y(t, 213), 16);
    draw_row(p->ctx, t, Y(t, 216), 14, l2, v2);
  }
}

static void was_caption(time_t sched, time_t est, bool live, char *buf, size_t n) {
  char a[12];
  if (est && (est - sched) / 60 != 0) {
    fmt_clock(sched, a, sizeof(a), true);
    snprintf(buf, n, "was %s", a);
  } else {
    snprintf(buf, n, live ? "On time" : "Scheduled");
  }
}

static void term_line(const char *term, char *buf, size_t n, const char *fallback) {
  if (!term[0]) snprintf(buf, n, "%s", fallback);
  else if (term[0] == 'T' || strlen(term) > 2) snprintf(buf, n, "%s", term);
  else snprintf(buf, n, "Terminal %s", term);
}

#define DASH "\xe2\x80\x94"

static void page_departure(Page *p, Flight *f, FlightStatus st, time_t now) {
  char sub[24], day[16], big[12], cap[24], clock[12];
  day_label(f->dep_sched, now, day, sizeof(day));
  term_line(f->dep_term, sub, sizeof(sub), day);
  header(p, 100, "Departure", NULL, NULL, f->orig, sub);
  fmt_clock(flight_dep(f), big, sizeof(big), false);
  const char *gate = f->dep_gate[0] ? f->dep_gate : DASH;
  if (st == ST_DEPARTED || st == ST_LANDED) {
    detail_body(p, big, GColorBlack, "Departed", "Gate", gate, "Flight", f->number);
    return;
  }
  was_caption(f->dep_sched, f->dep_est, f->live, cap, sizeof(cap));
  // Boarding is an estimate (no API publishes it), so the label says so; it goes on the
  // wider top row to fit.
  fmt_clock(flight_dep(f) - BOARDING_LEAD, clock, sizeof(clock), true);
  bool late = f->dep_est && f->dep_est - f->dep_sched >= DELAY_THRESHOLD;
  detail_body(p, big, late ? accent_for_status(ST_DELAYED) : GColorBlack, cap,
              "Est. boarding", clock, "Gate", gate);
}

static void page_arrival(Page *p, Flight *f, FlightStatus st) {
  char sub[24], big[12], cap[24], belt[16], wx[16];
  term_line(f->arr_term, sub, sizeof(sub), f->city);
  header(p, 100, "Arrival", NULL, NULL, f->dest, sub);
  fmt_clock(flight_arr(f), big, sizeof(big), false);
  if (st == ST_LANDED) snprintf(cap, sizeof(cap), "Landed");
  else was_caption(f->arr_sched, f->arr_est, f->live, cap, sizeof(cap));
  const char *gate = f->arr_gate[0] ? f->arr_gate : DASH;
  if (f->belt[0]) {
    snprintf(belt, sizeof(belt), "Belt %s", f->belt);
    detail_body(p, big, GColorBlack, cap, "Gate", gate, "Bags", belt);
  } else if (f->wx_icon != WX_NONE) {
    snprintf(wx, sizeof(wx), "%d\xc2\xb0", f->wx_temp);
    detail_body(p, big, GColorBlack, cap, "Gate", gate, weather_label(f->wx_icon), wx);
  } else {
    detail_body(p, big, GColorBlack, cap, "Gate", gate, NULL, NULL);
  }
}

static void page_aircraft(Page *p, Flight *f) {
  char big[12], dur[16];
  int32_t secs = f->arr_sched - f->dep_sched;
  fmt_duration(secs, dur, sizeof(dur));
  header(p, 100, "Aircraft", NULL, NULL, f->aircraft[0] ? f->aircraft : "Not assigned",
         f->reg[0] ? f->reg : f->number);
  const char *dist = f->distance[0] ? f->distance : DASH;
  if (f->seat[0]) {
    detail_body(p, f->seat, GColorBlack, "Your seat", "Distance", dist, "Flight", dur);
  } else {
    fmt_hm(secs, big, sizeof(big));
    detail_body(p, big, GColorBlack, "Flight time", "Distance", dist, "Flight", f->number);
  }
}

static void flight_update(Layer *layer, GContext *ctx) {
  GRect b = layer_get_bounds(layer);
  Theme t = theme_for(b);
  graphics_context_set_fill_color(ctx, GColorWhite);
  graphics_fill_rect(ctx, b, 0, GCornerNone);
  Flight *f = cur_flight();
  if (!f) return;
  time_t now = time(NULL);
  FlightStatus st = flight_status(f, now);
  Page p = {ctx, &t, band_for_status(st)};
  switch (s_page) {
    case 0: page_overview(&p, f, st, now); break;
    case 1: page_departure(&p, f, st, now); break;
    case 2: p.band = band_arrival(); page_arrival(&p, f, st); break;
    default: p.band = band_aircraft(); page_aircraft(&p, f); break;
  }
}

static void flight_step(int dir) {
  int n = s_page + dir;
  if (n < 0 || n >= PAGES) return;
  s_page = n;
  start_wipe(s_last_band);
  layer_mark_dirty(s_flight_layer);
}

static void flight_up(ClickRecognizerRef r, void *ctx) { flight_step(-1); }
static void flight_down(ClickRecognizerRef r, void *ctx) { flight_step(1); }
static void flight_select(ClickRecognizerRef r, void *ctx) { open_actions(); }

static void flight_clicks(void *ctx) {
  window_single_click_subscribe(BUTTON_ID_UP, flight_up);
  window_single_click_subscribe(BUTTON_ID_DOWN, flight_down);
  window_single_click_subscribe(BUTTON_ID_SELECT, flight_select);
}

static void open_flight(int i) {
  if (g_count == 0) return;
  set_cur(i);
  s_page = 0;
  window_stack_push(s_flight_win, true);
}

#if TOUCH_SUPPORTED
static void tap_cb(const Recognizer *r, RecognizerEvent ev) {
  if (ev != RecognizerEvent_Completed) return;
  flight_step(s_page == PAGES - 1 ? -(PAGES - 1) : 1);
}

static void swipe_cb(const Recognizer *r, RecognizerEvent ev) {
  if (ev != RecognizerEvent_Completed) return;
  flight_step(swipe_recognizer_get_direction(r) == SwipeDirection_Up ? 1 : -1);
}
#endif

static void flight_load(Window *w) {
  Layer *root = window_get_root_layer(w);
  s_flight_layer = layer_create(layer_get_bounds(root));
  layer_set_update_proc(s_flight_layer, flight_update);
  layer_add_child(root, s_flight_layer);
#if TOUCH_SUPPORTED
  window_attach_recognizer(w, tap_recognizer_create(tap_cb, NULL));
  window_attach_recognizer(
      w, swipe_recognizer_create(swipe_cb, NULL, SwipeDirection_Up | SwipeDirection_Down));
#endif
}

static void flight_appear(Window *w) {
  if (s_page == 0) start_wipe(GColorWhite);
}

static void flight_unload(Window *w) {
  if (s_wipe_anim) animation_unschedule(s_wipe_anim);
  layer_destroy(s_flight_layer);
  s_flight_layer = NULL;
}

// ---- Trips list -----------------------------------------------------------------

static uint16_t list_rows(MenuLayer *m, uint16_t s, void *ctx) { return g_count; }

static int16_t list_height(MenuLayer *m, MenuIndex *i, void *ctx) {
  GRect b = layer_get_bounds(menu_layer_get_layer(m));
  bool sel = PBL_IF_ROUND_ELSE(menu_layer_is_index_selected(m, i), true);
  return sel ? b.size.h * 76 / 260 : b.size.h * 56 / 260;
}

static void list_draw(GContext *ctx, const Layer *cell, MenuIndex *idx, void *data) {
  Flight *f = &g_flights[idx->row];
  GRect b = layer_get_bounds(cell);
  GRect screen = layer_get_bounds(menu_layer_get_layer(s_list_menu));
  Theme t = theme_for(screen);
  t.c.x = b.size.w / 2;
  t.round = false;  // the menu already keeps rows inside the circle
  bool large = t.w >= 200;
  time_t now = time(NULL);
  FlightStatus st = flight_status(f, now);
  char day[16], line[40];
  day_label(f->dep_sched, now, day, sizeof(day));
  if (menu_cell_layer_is_highlighted(cell)) {
    Band band = band_for_status(st);
    graphics_context_set_fill_color(ctx, band.bg);
    graphics_fill_rect(ctx, b, 0, GCornerNone);
    int y = (b.size.h - (large ? 56 : 44)) / 2;
    draw_route(ctx, &t, f->orig, f->dest, t.large, y - 2, large ? 34 : 28, band.fg);
    if (st == ST_DELAYED) {
      char d[12];
      fmt_duration(f->dep_est - f->dep_sched, d, sizeof(d));
      snprintf(line, sizeof(line), "%s \xc2\xb7 Delayed %s", day, d);
    } else if (st == ST_UNKNOWN) {
      snprintf(line, sizeof(line), "%s \xc2\xb7 %s", day, f->number);
    } else {
      snprintf(line, sizeof(line), "%s \xc2\xb7 %s", day, status_label(st));
    }
    draw_text(ctx, &t, line, t.small, y + (large ? 34 : 26), 22, band.fg);
  } else {
    int y = (b.size.h - (large ? 46 : 36)) / 2;
    draw_text(ctx, &t, day, t.small, y - 2, 22, dim_text());
    draw_route(ctx, &t, f->orig, f->dest, t.medium, y + (large ? 14 : 11), large ? 30 : 24,
               dim_text());
  }
}

static void list_select(MenuLayer *m, MenuIndex *i, void *ctx) {
  if (g_count) open_flight(i->row);
  else data_send(CMD_REFRESH, NULL);
}

static void list_long(MenuLayer *m, MenuIndex *i, void *ctx) {
  if (g_count) set_cur(i->row);
  open_actions();
}

static void empty_update(Layer *layer, GContext *ctx) {
  Theme t = theme_for(layer_get_bounds(layer));
  graphics_context_set_fill_color(ctx, GColorWhite);
  graphics_fill_rect(ctx, layer_get_bounds(layer), 0, GCornerNone);
  draw_hero_plane(ctx, &t, Y(&t, 70));
  draw_text(ctx, &t, "Contrail", t.large, Y(&t, 100), 34, GColorBlack);
  const char *msg = g_syncing ? "Syncing flights\xe2\x80\xa6"
                    : g_message[0] ? g_message
                                   : "No upcoming flights";
  draw_text(ctx, &t, msg, t.small_bold, Y(&t, 142), 44, GColorBlack);
  if (!g_syncing) draw_text(ctx, &t, "Select to refresh", t.small, Y(&t, 196), 22, dim_text());
}

static void list_load(Window *w) {
  Layer *root = window_get_root_layer(w);
  GRect b = layer_get_bounds(root);
  s_list_menu = menu_layer_create(b);
  menu_layer_set_callbacks(s_list_menu, NULL, (MenuLayerCallbacks){
    .get_num_rows = list_rows,
    .get_cell_height = list_height,
    .draw_row = list_draw,
    .select_click = list_select,
    .select_long_click = list_long,
  });
  menu_layer_set_highlight_colors(s_list_menu, GColorWhite, GColorBlack);
  // With no rows the menu still delivers Select, which refreshes (see list_select).
  menu_layer_set_click_config_onto_window(s_list_menu, w);
  layer_add_child(root, menu_layer_get_layer(s_list_menu));
  s_empty_layer = layer_create(b);
  layer_set_update_proc(s_empty_layer, empty_update);
  layer_add_child(root, s_empty_layer);
  redraw_all();
}

static void list_appear(Window *w) {
  redraw_all();
  if (g_count) {
    menu_layer_set_selected_index(s_list_menu, MenuIndex(0, s_cur), MenuRowAlignCenter, false);
  }
}

static void list_unload(Window *w) {
  menu_layer_destroy(s_list_menu);
  s_list_menu = NULL;
  layer_destroy(s_empty_layer);
  s_empty_layer = NULL;
}

// ---- actions --------------------------------------------------------------------

static uint16_t action_rows(MenuLayer *m, uint16_t s, void *ctx) { return g_count ? 3 : 1; }

static void action_draw(GContext *ctx, const Layer *cell, MenuIndex *idx, void *data) {
  char sub[32];
  Flight *f = cur_flight();
  switch (idx->row) {
    case 0:
      fmt_ago(g_sync_time, time(NULL), sub, sizeof(sub));
      menu_cell_basic_draw(ctx, cell, g_syncing ? "Syncing\xe2\x80\xa6" : "Refresh now", sub,
                           NULL);
      break;
    case 1:
      menu_cell_basic_draw(ctx, cell, "Pin to timeline", f ? f->number : "", NULL);
      break;
    default:
      menu_cell_basic_draw(ctx, cell, "Hide this flight", f ? f->number : "", NULL);
      break;
  }
}

static void action_select(MenuLayer *m, MenuIndex *i, void *ctx) {
  Flight *f = cur_flight();
  switch (i->row) {
    case 0: data_send(CMD_REFRESH, NULL); break;
    case 1: if (f) data_send(CMD_PIN, f->id); break;
    default:
      if (f) data_send(CMD_HIDE, f->id);
      // The hidden flight's pages are stale now: go back to Trips.
      window_stack_remove(s_flight_win, false);
      break;
  }
  window_stack_pop(true);
}

static void action_load(Window *w) {
  Layer *root = window_get_root_layer(w);
  s_action_menu = menu_layer_create(layer_get_bounds(root));
  menu_layer_set_callbacks(s_action_menu, NULL, (MenuLayerCallbacks){
    .get_num_rows = action_rows,
    .draw_row = action_draw,
    .select_click = action_select,
  });
  menu_layer_set_highlight_colors(s_action_menu,
                                  PBL_IF_COLOR_ELSE(GColorCobaltBlue, GColorBlack), GColorWhite);
  menu_layer_set_click_config_onto_window(s_action_menu, w);
  layer_add_child(root, menu_layer_get_layer(s_action_menu));
}

static void action_unload(Window *w) {
  menu_layer_destroy(s_action_menu);
  s_action_menu = NULL;
}

static void open_actions(void) { window_stack_push(s_action_win, true); }

// ---- app lifecycle --------------------------------------------------------------

static void tick(struct tm *t, TimeUnits changed) {
  if (s_flight_layer) layer_mark_dirty(s_flight_layer);
  if (s_list_menu) menu_layer_reload_data(s_list_menu);
  // The phone decides whether live data is due; this just keeps it ticking.
  if (t->tm_min % 10 == 0) data_send(CMD_REFRESH, NULL);
}

static Window *make_window(WindowHandlers h, ClickConfigProvider clicks) {
  Window *w = window_create();
  window_set_background_color(w, GColorWhite);
  window_set_window_handlers(w, h);
  if (clicks) window_set_click_config_provider(w, clicks);
  return w;
}

static void init(void) {
  data_init(on_data_changed);
  set_cur(data_next_index(time(NULL)));

  s_list_win = make_window((WindowHandlers){.load = list_load, .appear = list_appear,
                                            .unload = list_unload}, NULL);
  s_flight_win = make_window((WindowHandlers){.load = flight_load, .appear = flight_appear,
                                              .unload = flight_unload},
                             flight_clicks);
  s_action_win = make_window((WindowHandlers){.load = action_load, .unload = action_unload},
                             NULL);
  window_stack_push(s_list_win, false);

  // Opened from a timeline pin or a pre-departure wakeup: go straight to that flight.
  if (launch_reason() == APP_LAUNCH_TIMELINE_ACTION) {
    int i = data_index_for_hash(launch_get_args());
    if (i >= 0) open_flight(i);
  } else if (launch_reason() == APP_LAUNCH_WAKEUP && g_count) {
    vibes_short_pulse();
    open_flight(data_next_index(time(NULL)));
  }
#if TOUCH_SUPPORTED
  app_touch_navigation_enable(true);
#endif
  tick_timer_service_subscribe(MINUTE_UNIT, tick);
}

static void deinit(void) {
  tick_timer_service_unsubscribe();
  data_deinit();
  window_destroy(s_action_win);
  window_destroy(s_flight_win);
  window_destroy(s_list_win);
}

int main(void) {
  init();
  app_event_loop();
  deinit();
}
