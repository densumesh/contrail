#include "data.h"

#define PKEY_COUNT 1
#define PKEY_SYNC 2
#define PKEY_MSG 3
#define PKEY_FLIGHT_BASE 10

#define BOARDING_LEAD (40 * 60)
#define DELAY_THRESHOLD (10 * 60)

Flight g_flights[MAX_FLIGHTS];
int g_count;
time_t g_sync_time;
bool g_syncing;
char g_message[80];
char g_toast[48];
time_t g_toast_until;

static Flight s_stage[MAX_FLIGHTS];
static int s_stage_count;
static DataChangedHandler s_handler;

static void notify(void) {
  if (s_handler) s_handler();
}

// ---- persistence ----------------------------------------------------------

static void save(void) {
  persist_write_int(PKEY_COUNT, g_count);
  persist_write_int(PKEY_SYNC, (int32_t)g_sync_time);
  persist_write_string(PKEY_MSG, g_message);
  for (int i = 0; i < g_count; i++) {
    persist_write_data(PKEY_FLIGHT_BASE + i, &g_flights[i], sizeof(Flight));
  }
}

static void load(void) {
  g_count = 0;
  if (!persist_exists(PKEY_COUNT)) return;
  int n = persist_read_int(PKEY_COUNT);
  if (n < 0 || n > MAX_FLIGHTS) n = 0;
  for (int i = 0; i < n; i++) {
    if (persist_read_data(PKEY_FLIGHT_BASE + i, &g_flights[i], sizeof(Flight)) !=
        (int)sizeof(Flight)) {
      break;  // struct changed between versions: drop the rest
    }
    g_count = i + 1;
  }
  g_sync_time = persist_read_int(PKEY_SYNC);
  if (persist_exists(PKEY_MSG)) persist_read_string(PKEY_MSG, g_message, sizeof(g_message));
}

// Wake the app 3h and 1h before the next departure so live data and timeline
// pins get refreshed even if the app hasn't been opened.
static void schedule_wakeups(void) {
  wakeup_cancel_all();
  time_t now = time(NULL);
  int scheduled = 0;
  for (int i = 0; i < g_count && scheduled < 4; i++) {
    FlightStatus st = flight_status(&g_flights[i], now);
    if (st == ST_CANCELLED || st == ST_LANDED || st == ST_DEPARTED) continue;
    time_t dep = flight_dep(&g_flights[i]);
    const int leads[] = {3 * 3600, 3600};
    for (int k = 0; k < 2; k++) {
      time_t at = dep - leads[k];
      if (at > now + 120 && wakeup_schedule(at, i, true) >= 0) scheduled++;
    }
  }
}

// ---- messaging --------------------------------------------------------------

static void copy_str(DictionaryIterator *it, uint32_t key, char *dst, size_t n) {
  Tuple *t = dict_find(it, key);
  if (t && t->type == TUPLE_CSTRING) {
    strncpy(dst, t->value->cstring, n - 1);
    dst[n - 1] = '\0';
  } else {
    dst[0] = '\0';
  }
}

static int32_t get_int(DictionaryIterator *it, uint32_t key) {
  Tuple *t = dict_find(it, key);
  return t ? t->value->int32 : 0;
}

static void inbox_received(DictionaryIterator *it, void *context) {
  int cmd = get_int(it, MESSAGE_KEY_CMD);
  switch (cmd) {
    case CMD_SYNCING:
      g_syncing = true;
      notify();
      break;
    case CMD_BEGIN:
      s_stage_count = get_int(it, MESSAGE_KEY_COUNT);
      if (s_stage_count > MAX_FLIGHTS) s_stage_count = MAX_FLIGHTS;
      if (s_stage_count < 0) s_stage_count = 0;
      memset(s_stage, 0, sizeof(s_stage));
      break;
    case CMD_FLIGHT: {
      int i = get_int(it, MESSAGE_KEY_IDX);
      if (i < 0 || i >= s_stage_count) break;
      Flight *f = &s_stage[i];
      copy_str(it, MESSAGE_KEY_FL_ID, f->id, sizeof(f->id));
      copy_str(it, MESSAGE_KEY_NUMBER, f->number, sizeof(f->number));
      copy_str(it, MESSAGE_KEY_ORIG, f->orig, sizeof(f->orig));
      copy_str(it, MESSAGE_KEY_DEST, f->dest, sizeof(f->dest));
      copy_str(it, MESSAGE_KEY_DEP_TERM, f->dep_term, sizeof(f->dep_term));
      copy_str(it, MESSAGE_KEY_DEP_GATE, f->dep_gate, sizeof(f->dep_gate));
      copy_str(it, MESSAGE_KEY_ARR_TERM, f->arr_term, sizeof(f->arr_term));
      copy_str(it, MESSAGE_KEY_ARR_GATE, f->arr_gate, sizeof(f->arr_gate));
      copy_str(it, MESSAGE_KEY_BELT, f->belt, sizeof(f->belt));
      copy_str(it, MESSAGE_KEY_AIRCRAFT, f->aircraft, sizeof(f->aircraft));
      copy_str(it, MESSAGE_KEY_REG, f->reg, sizeof(f->reg));
      copy_str(it, MESSAGE_KEY_SEAT, f->seat, sizeof(f->seat));
      copy_str(it, MESSAGE_KEY_DISTANCE, f->distance, sizeof(f->distance));
      copy_str(it, MESSAGE_KEY_CITY, f->city, sizeof(f->city));
      f->wx_temp = get_int(it, MESSAGE_KEY_WX_TEMP);
      f->wx_icon = get_int(it, MESSAGE_KEY_WX_ICON);
      f->wx_day = get_int(it, MESSAGE_KEY_WX_DAY) != 0;
      f->dep_sched = get_int(it, MESSAGE_KEY_DEP_SCHED);
      f->dep_est = get_int(it, MESSAGE_KEY_DEP_EST);
      f->arr_sched = get_int(it, MESSAGE_KEY_ARR_SCHED);
      f->arr_est = get_int(it, MESSAGE_KEY_ARR_EST);
      f->status = get_int(it, MESSAGE_KEY_STATUS);
      f->live = f->dep_est != 0 || f->status != ST_UNKNOWN;
      break;
    }
    case CMD_END:
      memcpy(g_flights, s_stage, sizeof(s_stage));
      g_count = s_stage_count;
      g_sync_time = get_int(it, MESSAGE_KEY_SYNC_TIME);
      g_syncing = false;
      g_message[0] = '\0';
      save();
      schedule_wakeups();
      notify();
      break;
    case CMD_ERROR:
      g_syncing = false;
      copy_str(it, MESSAGE_KEY_MSG, g_message, sizeof(g_message));
      persist_write_string(PKEY_MSG, g_message);
      if (g_count > 0) {
        strncpy(g_toast, g_message, sizeof(g_toast) - 1);
        g_toast[sizeof(g_toast) - 1] = '\0';
        g_toast_until = time(NULL) + 4;
      }
      notify();
      break;
    case CMD_TOAST:
      copy_str(it, MESSAGE_KEY_MSG, g_toast, sizeof(g_toast));
      g_toast_until = time(NULL) + 3;
      vibes_short_pulse();
      notify();
      break;
  }
}

static void inbox_dropped(AppMessageResult reason, void *context) {
  APP_LOG(APP_LOG_LEVEL_WARNING, "inbox dropped: %d", (int)reason);
}

void data_send(int cmd, const char *flight_id) {
  DictionaryIterator *it;
  if (app_message_outbox_begin(&it) != APP_MSG_OK) return;
  dict_write_int32(it, MESSAGE_KEY_CMD, cmd);
  if (flight_id) dict_write_cstring(it, MESSAGE_KEY_FL_ID, flight_id);
  if (app_message_outbox_send() == APP_MSG_OK && cmd == CMD_REFRESH) {
    g_syncing = true;
    notify();
  }
}

void data_init(DataChangedHandler handler) {
  s_handler = handler;
  load();
  app_message_register_inbox_received(inbox_received);
  app_message_register_inbox_dropped(inbox_dropped);
  app_message_open(1024, 128);
}

void data_deinit(void) {
  app_message_deregister_callbacks();
}

// ---- derived values -----------------------------------------------------------

time_t flight_dep(const Flight *f) {
  return f->dep_est ? f->dep_est : f->dep_sched;
}

time_t flight_arr(const Flight *f) {
  return f->arr_est ? f->arr_est : f->arr_sched;
}

// The phone's status can be stale when the watch is offline, so the clock
// moves a flight forward through its phases on its own.
FlightStatus flight_status(const Flight *f, time_t now) {
  if (f->status == ST_CANCELLED || f->status == ST_DIVERTED || f->status == ST_LANDED) {
    return f->status;
  }
  time_t dep = flight_dep(f);
  time_t arr = flight_arr(f);
  if (f->status == ST_DEPARTED || (dep && now >= dep)) {
    return (arr && now >= arr) ? ST_LANDED : ST_DEPARTED;
  }
  if (f->dep_est && f->dep_est - f->dep_sched >= DELAY_THRESHOLD) return ST_DELAYED;
  if (f->status == ST_BOARDING || (dep && now >= dep - BOARDING_LEAD)) return ST_BOARDING;
  if (f->status == ST_DELAYED) return ST_DELAYED;
  return f->live ? ST_SCHEDULED : ST_UNKNOWN;
}

// First flight that hasn't been on the ground for more than 30 minutes.
int data_next_index(time_t now) {
  for (int i = 0; i < g_count; i++) {
    if (flight_arr(&g_flights[i]) + 30 * 60 > now) return i;
  }
  return g_count > 0 ? g_count - 1 : 0;
}

uint32_t id_hash(const char *s) {
  uint32_t h = 5381;
  while (*s) h = ((h << 5) + h) + (uint8_t)*s++;
  return h & 0x7fffffff;
}

int data_index_for_hash(uint32_t hash) {
  for (int i = 0; i < g_count; i++) {
    if (id_hash(g_flights[i].id) == hash) return i;
  }
  return -1;
}
