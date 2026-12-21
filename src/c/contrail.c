// Contrail: your Flighty trips on a Pebble.
//
// Window stack:  list (root)  ->  glance (next flight)  ->  details (3 pages)
//                long-press Select anywhere opens the actions menu.

#include <pebble.h>
#include "data.h"
#include "draw.h"

#if PBL_API_EXISTS(tap_recognizer_create)
#define TOUCH_SUPPORTED 1
#else
#define TOUCH_SUPPORTED 0
#endif

static Window *s_list_win, *s_glance_win, *s_detail_win, *s_action_win;
static MenuLayer *s_list_menu, *s_action_menu;
static Layer *s_glance_layer, *s_detail_layer;
static int s_cur;           // flight shown in glance/details
static char s_cur_id[24];   // keeps the selection across re-syncs
static int s_page;          // details page 0..2
static AppTimer *s_toast_timer;

#define DETAIL_PAGES 3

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
  if (s_glance_layer) layer_mark_dirty(s_glance_layer);
  if (s_detail_layer) layer_mark_dirty(s_detail_layer);
  if (s_list_menu) menu_layer_reload_data(s_list_menu);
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
static void open_details(void);

// ---- shared text helpers ----------------------------------------------------------

static void place(char *buf, size_t n, const char *code, const char *term, const char *gate) {
  char t[8] = "";
  if (term[0]) snprintf(t, sizeof(t), (term[0] == 'T' || strlen(term) > 2) ? " %s" : " T%s", term);
  if (gate[0]) snprintf(buf, n, "%s%s · %s", code, t, gate);
  else snprintf(buf, n, "%s%s", code, t);
}

static void day_label(time_t t, time_t now, char *buf, size_t n) {
  struct tm a = *localtime(&t);
  struct tm b = *localtime(&now);
  int diff = (a.tm_year - b.tm_year) * 366 + (a.tm_yday - b.tm_yday);
  if (diff == 0) snprintf(buf, n, "Today");
  else if (diff == 1) snprintf(buf, n, "Tomorrow");
  else if (diff == -1) snprintf(buf, n, "Yesterday");
  else strftime(buf, n, "%b %e", &a);
}

// ---- animations ------------------------------------------------------------------
// Short on purpose: the ring sweeps in, glance text settles into place, and detail
// pages slide sideways. Each is a few hundred ms so the display never feels laggy.

static Animation *s_sweep_anim;
static AnimationProgress s_sweep = ANIMATION_NORMALIZED_MAX;
static int s_sweep_dir;  // -1/1 when stepping between flights, 0 on open
static PropertyAnimation *s_slide;

static void sweep_update(Animation *a, const AnimationProgress p) {
  s_sweep = p;
  if (s_glance_layer) layer_mark_dirty(s_glance_layer);
}

static void sweep_teardown(Animation *a) {
  s_sweep_anim = NULL;
  s_sweep = ANIMATION_NORMALIZED_MAX;
  if (s_glance_layer) layer_mark_dirty(s_glance_layer);
}

static const AnimationImplementation s_sweep_impl = {
  .update = sweep_update,
  .teardown = sweep_teardown,
};

static void start_sweep(int dir) {
  if (s_sweep_anim) animation_unschedule(s_sweep_anim);
  s_sweep_dir = dir;
  s_sweep = 0;
  s_sweep_anim = animation_create();
  animation_set_duration(s_sweep_anim, 450);
  animation_set_curve(s_sweep_anim, AnimationCurveEaseOut);
  animation_set_implementation(s_sweep_anim, &s_sweep_impl);
  animation_schedule(s_sweep_anim);
}

static void stop_sweep(void) {
  if (s_sweep_anim) animation_unschedule(s_sweep_anim);
}

static void slide_stopped(Animation *a, bool finished, void *ctx) {
  s_slide = NULL;
}

static void stop_slide(void) {
  if (s_slide) animation_unschedule(property_animation_get_animation(s_slide));
}

static void start_slide(int dir) {
  stop_slide();
  GRect to = layer_get_bounds(window_get_root_layer(s_detail_win));
  GRect from = to;
  from.origin.x = dir * to.size.w / 2;
  s_slide = property_animation_create_layer_frame(s_detail_layer, &from, &to);
  Animation *a = property_animation_get_animation(s_slide);
  animation_set_duration(a, 220);
  animation_set_curve(a, AnimationCurveEaseOut);
  animation_set_handlers(a, (AnimationHandlers){.stopped = slide_stopped}, NULL);
  animation_schedule(a);
}

// ---- glance window -------------------------------------------------------------

static void draw_empty(GContext *ctx, const Theme *t, GRect b) {
  draw_ring(ctx, b, 0, GColorLightGray, false);
  draw_hero_plane(ctx, t, ty(t, -84));
  graphics_context_set_text_color(ctx, GColorBlack);
  draw_text_c(ctx, t, "Contrail", t->big, ty(t, -58), 34);
  const char *msg = g_syncing ? "Syncing flights..."
                    : g_message[0] ? g_message
                                   : "No upcoming flights";
  draw_text_c(ctx, t, msg, t->small_bold, ty(t, -16), 44);
  if (!g_syncing && !g_message[0]) {
    graphics_context_set_text_color(ctx, PBL_IF_COLOR_ELSE(GColorDarkGray, GColorBlack));
    draw_text_c(ctx, t, "Hold Select to refresh", t->small, ty(t, 30), 44);
  }
}

static void glance_update(Layer *layer, GContext *ctx) {
  GRect b = layer_get_bounds(layer);
  Theme t = theme_for(b);
  time_t now = time(NULL);
  graphics_context_set_fill_color(ctx, GColorWhite);
  graphics_fill_rect(ctx, b, 0, GCornerNone);

  Flight *f = cur_flight();
  if (!f) {
    draw_empty(ctx, &t, b);
    return;
  }
  FlightStatus st = flight_status(f, now);
  time_t dep = flight_dep(f), arr = flight_arr(f);
  bool airborne = st == ST_DEPARTED;
  bool done = st == ST_LANDED || st == ST_CANCELLED || st == ST_DIVERTED;

  // Ring: countdown over the last 24h before departure, then flight progress.
  int32_t pm;
  if (airborne) pm = arr > dep ? (int32_t)((now - dep) * 1000 / (arr - dep)) : 0;
  else if (done) pm = 1000;
  else pm = 1000 - (int32_t)((dep - now) * 1000 / (24 * 3600));
  if (pm < 0) pm = 0;
  if (pm > 1000) pm = 1000;
  pm = pm * s_sweep / ANIMATION_NORMALIZED_MAX;
  draw_ring(ctx, b, pm, status_color(st), !done);

  // While stepping between flights, the text settles in from the direction of travel.
  int o = s_sweep_dir * 24 * (ANIMATION_NORMALIZED_MAX - s_sweep) / ANIMATION_NORMALIZED_MAX;

  draw_hero_plane(ctx, &t, ty(&t, -84) + o);
  draw_route(ctx, f->orig, f->dest, t.big, t.c.x, ty(&t, -60) + o, 34, GColorBlack);

  char main[40], sub[48], a[20];
  switch (st) {
    case ST_UNKNOWN:
    case ST_SCHEDULED:
    case ST_DELAYED: {
      int32_t to_dep = dep - now;
      if (to_dep > 24 * 3600 || to_dep <= 40 * 60) {
        fmt_duration(to_dep, a, sizeof(a));
        snprintf(main, sizeof(main), "Departs in %s", a);
      } else {
        fmt_duration(to_dep - 40 * 60, a, sizeof(a));
        snprintf(main, sizeof(main), "Boards in %s", a);
      }
      if (f->dep_gate[0]) {
        snprintf(sub, sizeof(sub), "%s · Gate %s", f->number, f->dep_gate);
      } else {
        fmt_time(dep, now, a, sizeof(a));
        snprintf(sub, sizeof(sub), "%s · %s", f->number, a);
      }
      break;
    }
    case ST_BOARDING:
      fmt_duration(dep - now, a, sizeof(a));
      snprintf(main, sizeof(main), dep > now ? "Departs in %s" : "Departing", a);
      if (f->dep_gate[0]) snprintf(sub, sizeof(sub), "%s · Gate %s", f->number, f->dep_gate);
      else snprintf(sub, sizeof(sub), "%s · Boarding", f->number);
      break;
    case ST_DEPARTED:
      fmt_duration(arr - now, a, sizeof(a));
      snprintf(main, sizeof(main), "%s left", a);
      fmt_time(arr, now, a, sizeof(a));
      snprintf(sub, sizeof(sub), "%s · Lands %s", f->number, a);
      break;
    case ST_LANDED:
      fmt_time(arr, now, a, sizeof(a));
      snprintf(main, sizeof(main), "Landed %s", a);
      if (f->belt[0]) snprintf(sub, sizeof(sub), "%s · Belt %s", f->dest, f->belt);
      else place(sub, sizeof(sub), f->dest, f->arr_term, f->arr_gate);
      break;
    default:
      snprintf(main, sizeof(main), "%s", status_label(st));
      snprintf(sub, sizeof(sub), "%s · Check with airline", f->number);
      break;
  }
  if (g_toast_until > now) snprintf(sub, sizeof(sub), "%s", g_toast);
  else if (g_syncing) snprintf(sub, sizeof(sub), "Syncing...");
  graphics_context_set_text_color(ctx, GColorBlack);
  draw_text_c(ctx, &t, main, t.main, ty(&t, -26) + o, 30);
  graphics_context_set_text_color(ctx, PBL_IF_COLOR_ELSE(GColorDarkGray, GColorBlack));
  draw_text_c(ctx, &t, sub, t.small, ty(&t, 4) + o, 24);

  char pill[40];
  if (st == ST_DELAYED) {
    fmt_duration(f->dep_est - f->dep_sched, a, sizeof(a));
    snprintf(pill, sizeof(pill), "Delayed %s", a);
  } else {
    snprintf(pill, sizeof(pill), "%s", status_label(st));
  }
  draw_pill(ctx, &t, pill, ty(&t, 32) + o, status_color(st), status_text_color(st));
  draw_weather_line(ctx, &t, f, ty(&t, 62) + o, false);
  draw_page_dots(ctx, &t, ty(&t, 98), g_count, s_cur);
}

static void glance_step(int dir) {
  if (g_count == 0) return;
  int n = s_cur + dir;
  if (n < 0 || n >= g_count) {
    vibes_short_pulse();  // end of list
    return;
  }
  set_cur(n);
  start_sweep(dir);
}

static void glance_up(ClickRecognizerRef r, void *ctx) { glance_step(-1); }
static void glance_down(ClickRecognizerRef r, void *ctx) { glance_step(1); }
static void glance_select(ClickRecognizerRef r, void *ctx) { open_details(); }
static void long_select(ClickRecognizerRef r, void *ctx) { open_actions(); }

static void glance_clicks(void *ctx) {
  window_single_click_subscribe(BUTTON_ID_UP, glance_up);
  window_single_click_subscribe(BUTTON_ID_DOWN, glance_down);
  window_single_click_subscribe(BUTTON_ID_SELECT, glance_select);
  window_long_click_subscribe(BUTTON_ID_SELECT, 500, long_select, NULL);
}

// ---- details window ------------------------------------------------------------

static void time_pill(time_t sched, time_t est, char *buf, size_t n, GColor *bg, GColor *fg) {
  time_t now = time(NULL);
  char a[16];
  if (!est) {
    snprintf(buf, n, "No live data");
    *bg = status_color(ST_UNKNOWN);
    *fg = status_text_color(ST_UNKNOWN);
    return;
  }
  int32_t diff = (est - sched) / 60;
  if (diff == 0) {
    snprintf(buf, n, "On time");
  } else {
    fmt_time(est, now, a, sizeof(a));
    snprintf(buf, n, "Est %s %c%d", a, diff > 0 ? '+' : '-', (int)(diff > 0 ? diff : -diff));
  }
  FlightStatus look = diff >= 10 ? ST_DELAYED : ST_SCHEDULED;
  *bg = status_color(look);
  *fg = status_text_color(look);
}

static void detail_update(Layer *layer, GContext *ctx) {
  GRect b = layer_get_bounds(layer);
  Theme t = theme_for(b);
  time_t now = time(NULL);
  graphics_context_set_fill_color(ctx, GColorWhite);
  graphics_fill_rect(ctx, b, 0, GCornerNone);
  Flight *f = cur_flight();
  if (!f) return;
  FlightStatus st = flight_status(f, now);

  char title[16], head[40], l1[40] = "", l2[40] = "", pill[32], a[20], c[20];
  GColor bg = status_color(st), fg = status_text_color(st);
  snprintf(pill, sizeof(pill), "%s", status_label(st));
  bool lost = st == ST_CANCELLED || st == ST_DIVERTED;

  switch (s_page) {
    case 0:
      snprintf(title, sizeof(title), "Departure");
      place(head, sizeof(head), f->orig, f->dep_term, f->dep_gate);
      fmt_time(f->dep_sched, now, a, sizeof(a));
      snprintf(l1, sizeof(l1), "Sched %s", a);
      day_label(f->dep_sched, now, l2, sizeof(l2));
      if (st == ST_DEPARTED || st == ST_LANDED) {
        fmt_time(flight_dep(f), now, a, sizeof(a));
        snprintf(pill, sizeof(pill), "Departed %s", a);
        bg = status_color(ST_DEPARTED);
        fg = status_text_color(ST_DEPARTED);
      } else if (!lost) {
        time_pill(f->dep_sched, f->dep_est, pill, sizeof(pill), &bg, &fg);
      }
      break;
    case 1:
      snprintf(title, sizeof(title), "Arrival");
      place(head, sizeof(head), f->dest, f->arr_term, f->arr_gate);
      fmt_time(f->arr_sched, now, a, sizeof(a));
      snprintf(l1, sizeof(l1), "Sched %s", a);
      if (f->belt[0]) snprintf(l2, sizeof(l2), "Bags on belt %s", f->belt);
      if (st == ST_LANDED) {
        fmt_time(flight_arr(f), now, a, sizeof(a));
        snprintf(pill, sizeof(pill), "Landed %s", a);
      } else if (!lost) {
        time_pill(f->arr_sched, f->arr_est, pill, sizeof(pill), &bg, &fg);
      }
      break;
    default:
      snprintf(title, sizeof(title), "Aircraft");
      snprintf(head, sizeof(head), "%s", f->aircraft[0] ? f->aircraft : "Not assigned yet");
      if (f->reg[0] && f->seat[0]) snprintf(l1, sizeof(l1), "%s · Seat %s", f->reg, f->seat);
      else if (f->seat[0]) snprintf(l1, sizeof(l1), "Seat %s", f->seat);
      else snprintf(l1, sizeof(l1), "%s", f->reg);
      fmt_duration(f->arr_sched - f->dep_sched, c, sizeof(c));
      if (f->distance[0]) snprintf(l2, sizeof(l2), "%s · %s", f->distance, c);
      else snprintf(l2, sizeof(l2), "%s flight", c);
      break;
  }

  draw_hero_plane(ctx, &t, ty(&t, -84));
  graphics_context_set_text_color(ctx, PBL_IF_COLOR_ELSE(GColorDarkGray, GColorBlack));
  draw_text_c(ctx, &t, title, t.small, ty(&t, -60), 24);
  graphics_context_set_text_color(ctx, GColorBlack);
  draw_text_c(ctx, &t, head, t.main, ty(&t, -40), 30);
  graphics_context_set_text_color(ctx, PBL_IF_COLOR_ELSE(GColorDarkGray, GColorBlack));
  draw_text_c(ctx, &t, l1, t.small, ty(&t, -8), 24);
  draw_text_c(ctx, &t, l2, t.small, ty(&t, 12), 24);
  draw_pill(ctx, &t, pill, ty(&t, 40), bg, fg);
  if (s_page == 1) draw_weather_line(ctx, &t, f, ty(&t, 70), true);
  draw_page_dots(ctx, &t, ty(&t, 100), DETAIL_PAGES, s_page);
}

static void detail_step(int dir, bool wrap) {
  int n = s_page + dir;
  if (wrap) n = (n + DETAIL_PAGES) % DETAIL_PAGES;
  if (n < 0 || n >= DETAIL_PAGES) return;
  s_page = n;
  layer_mark_dirty(s_detail_layer);
  start_slide(dir);
}

static void detail_up(ClickRecognizerRef r, void *ctx) { detail_step(-1, false); }
static void detail_down(ClickRecognizerRef r, void *ctx) { detail_step(1, false); }
static void detail_select(ClickRecognizerRef r, void *ctx) { window_stack_pop(true); }

static void detail_clicks(void *ctx) {
  window_single_click_subscribe(BUTTON_ID_UP, detail_up);
  window_single_click_subscribe(BUTTON_ID_DOWN, detail_down);
  window_single_click_subscribe(BUTTON_ID_SELECT, detail_select);
  window_long_click_subscribe(BUTTON_ID_SELECT, 500, long_select, NULL);
}

static void open_details(void) {
  if (g_count == 0) return;
  s_page = 0;
  window_stack_push(s_detail_win, true);
}

// ---- touch (Round 2 / Time 2) --------------------------------------------------

#if TOUCH_SUPPORTED
static void tap_cb(const Recognizer *r, RecognizerEvent ev) {
  if (ev != RecognizerEvent_Completed) return;
  if (window_stack_get_top_window() == s_glance_win) open_details();
  else detail_step(1, true);
}

static void swipe_cb(const Recognizer *r, RecognizerEvent ev) {
  if (ev != RecognizerEvent_Completed) return;
  SwipeDirection d = swipe_recognizer_get_direction(r);
  int dir = (d == SwipeDirection_Up || d == SwipeDirection_Left) ? 1 : -1;
  if (window_stack_get_top_window() == s_glance_win) glance_step(dir);
  else detail_step(dir, false);
}

static void attach_touch(Window *w) {
  window_attach_recognizer(w, tap_recognizer_create(tap_cb, NULL));
  window_attach_recognizer(
      w, swipe_recognizer_create(swipe_cb, NULL,
                                 SwipeDirection_Up | SwipeDirection_Down | SwipeDirection_Left));
}
#endif

// ---- canvas windows -----------------------------------------------------------

static void canvas_load(Window *w) {
  Layer *root = window_get_root_layer(w);
  Layer *l = layer_create(layer_get_bounds(root));
  bool glance = w == s_glance_win;
  layer_set_update_proc(l, glance ? glance_update : detail_update);
  layer_add_child(root, l);
  if (glance) s_glance_layer = l;
  else s_detail_layer = l;
#if TOUCH_SUPPORTED
  attach_touch(w);
#endif
}

static void glance_appear(Window *w) {
  start_sweep(0);
}

static void canvas_unload(Window *w) {
  if (w == s_glance_win) {
    stop_sweep();
    layer_destroy(s_glance_layer);
    s_glance_layer = NULL;
  } else {
    stop_slide();
    layer_destroy(s_detail_layer);
    s_detail_layer = NULL;
  }
}

// ---- list window ---------------------------------------------------------------

static uint16_t list_rows(MenuLayer *m, uint16_t s, void *ctx) {
  return g_count ? g_count : 1;
}

static int16_t list_height(MenuLayer *m, MenuIndex *i, void *ctx) {
#ifdef PBL_ROUND
  return menu_layer_is_index_selected(m, i) ? 70 : 40;
#else
  return 60;
#endif
}

static void list_draw(GContext *ctx, const Layer *cell, MenuIndex *idx, void *data) {
  if (g_count == 0) {
    menu_cell_basic_draw(ctx, cell, "No flights",
                         g_syncing ? "Syncing..." : "Check phone settings", NULL);
    return;
  }
  Flight *f = &g_flights[idx->row];
  GRect b = layer_get_bounds(cell);
  Theme t = theme_for(GRect(0, 0, 260, 260));
  bool hl = menu_cell_layer_is_highlighted(cell);
  GColor fg = hl ? GColorWhite : GColorBlack;
  bool big = PBL_IF_ROUND_ELSE(hl, true);
  time_t now = time(NULL);
  if (big) {
    draw_route(ctx, f->orig, f->dest, t.main, b.size.w / 2, 2, 30, fg);
    char day[16], sub[32];
    day_label(f->dep_sched, now, day, sizeof(day));
    snprintf(sub, sizeof(sub), "%s · %s", day, f->number);
    graphics_context_set_text_color(ctx, fg);
    graphics_draw_text(ctx, sub, t.small, GRect(0, 32, b.size.w, 24),
                       GTextOverflowModeTrailingEllipsis, GTextAlignmentCenter, NULL);
  } else {
    draw_route(ctx, f->orig, f->dest, t.small_bold, b.size.w / 2, 8, 24, fg);
  }
}

static void list_select(MenuLayer *m, MenuIndex *i, void *ctx) {
  if (g_count == 0) {
    data_send(CMD_REFRESH, NULL);
    return;
  }
  set_cur(i->row);
  window_stack_push(s_glance_win, true);
}

static void list_long(MenuLayer *m, MenuIndex *i, void *ctx) {
  if (g_count) set_cur(i->row);
  open_actions();
}

static void list_load(Window *w) {
  Layer *root = window_get_root_layer(w);
  s_list_menu = menu_layer_create(layer_get_bounds(root));
  menu_layer_set_callbacks(s_list_menu, NULL, (MenuLayerCallbacks){
    .get_num_rows = list_rows,
    .get_cell_height = list_height,
    .draw_row = list_draw,
    .select_click = list_select,
    .select_long_click = list_long,
  });
  menu_layer_set_highlight_colors(s_list_menu, PBL_IF_COLOR_ELSE(GColorBlueMoon, GColorBlack),
                                  GColorWhite);
  menu_layer_set_click_config_onto_window(s_list_menu, w);
  layer_add_child(root, menu_layer_get_layer(s_list_menu));
}

static void list_appear(Window *w) {
  if (g_count) menu_layer_set_selected_index(s_list_menu, MenuIndex(0, s_cur),
                                             MenuRowAlignCenter, false);
}

static void list_unload(Window *w) {
  menu_layer_destroy(s_list_menu);
  s_list_menu = NULL;
}

// ---- actions window -------------------------------------------------------------

static uint16_t action_rows(MenuLayer *m, uint16_t s, void *ctx) {
  return g_count ? 3 : 1;
}

static void action_draw(GContext *ctx, const Layer *cell, MenuIndex *idx, void *data) {
  char sub[32];
  Flight *f = cur_flight();
  switch (idx->row) {
    case 0:
      fmt_ago(g_sync_time, time(NULL), sub, sizeof(sub));
      menu_cell_basic_draw(ctx, cell, g_syncing ? "Syncing..." : "Refresh now", sub, NULL);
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
      // The hidden flight's screens are now stale: go back to the list.
      window_stack_remove(s_detail_win, false);
      window_stack_remove(s_glance_win, false);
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
                                  PBL_IF_COLOR_ELSE(GColorBlueMoon, GColorBlack), GColorWhite);
  menu_layer_set_click_config_onto_window(s_action_menu, w);
  layer_add_child(root, menu_layer_get_layer(s_action_menu));
}

static void action_unload(Window *w) {
  menu_layer_destroy(s_action_menu);
  s_action_menu = NULL;
}

static void open_actions(void) {
  window_stack_push(s_action_win, true);
}

// ---- app lifecycle --------------------------------------------------------------

static void tick(struct tm *t, TimeUnits changed) {
  if (s_glance_layer) layer_mark_dirty(s_glance_layer);
  if (s_detail_layer) layer_mark_dirty(s_detail_layer);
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

  // Opened from a timeline pin: jump to that flight.
  if (launch_reason() == APP_LAUNCH_TIMELINE_ACTION) {
    int i = data_index_for_hash(launch_get_args());
    if (i >= 0) set_cur(i);
  }

  s_list_win = make_window((WindowHandlers){.load = list_load, .appear = list_appear,
                                            .unload = list_unload}, NULL);
  s_glance_win = make_window((WindowHandlers){.load = canvas_load, .appear = glance_appear,
                                              .unload = canvas_unload},
                             glance_clicks);
  s_detail_win = make_window((WindowHandlers){.load = canvas_load, .unload = canvas_unload},
                             detail_clicks);
  s_action_win = make_window((WindowHandlers){.load = action_load, .unload = action_unload},
                             NULL);

  window_stack_push(s_list_win, false);
  window_stack_push(s_glance_win, false);

  if (launch_reason() == APP_LAUNCH_WAKEUP) vibes_short_pulse();
#if TOUCH_SUPPORTED
  app_touch_navigation_enable(true);
#endif
  tick_timer_service_subscribe(MINUTE_UNIT, tick);
}

static void deinit(void) {
  tick_timer_service_unsubscribe();
  data_deinit();
  draw_deinit();
  window_destroy(s_action_win);
  window_destroy(s_detail_win);
  window_destroy(s_glance_win);
  window_destroy(s_list_win);
}

int main(void) {
  init();
  app_event_loop();
  deinit();
}
