#pragma once
#include <pebble.h>

#define MAX_FLIGHTS 8
#define BOARDING_LEAD (40 * 60)    // estimated boarding: this long before departure
#define DELAY_THRESHOLD (10 * 60)  // later than this counts as delayed

// Commands shared with src/pkjs/index.js (keep in sync).
enum {
  CMD_BEGIN = 1,    // phone -> watch: new flight set starts, COUNT = n
  CMD_FLIGHT = 2,   // phone -> watch: one flight, IDX = i
  CMD_END = 3,      // phone -> watch: set complete, SYNC_TIME = unix secs
  CMD_ERROR = 4,    // phone -> watch: MSG = problem to show
  CMD_TOAST = 5,    // phone -> watch: MSG = short confirmation
  CMD_SYNCING = 6,  // phone -> watch: a sync has started
  CMD_REFRESH = 10, // watch -> phone: sync now (force live refresh)
  CMD_PIN = 11,     // watch -> phone: push timeline pins for FL_ID
  CMD_HIDE = 12,    // watch -> phone: hide FL_ID from the list
};

typedef enum {
  ST_UNKNOWN = 0,
  ST_SCHEDULED,
  ST_DELAYED,
  ST_BOARDING,
  ST_DEPARTED,
  ST_LANDED,
  ST_CANCELLED,
  ST_DIVERTED,
} FlightStatus;

typedef enum {
  WX_NONE = 0,
  WX_CLEAR,
  WX_PARTLY,
  WX_CLOUDY,
  WX_FOG,
  WX_RAIN,
  WX_SNOW,
  WX_STORM,
} WeatherIcon;

typedef struct {
  char id[24];
  char number[10];
  char orig[4];
  char dest[4];
  char dep_term[5];
  char dep_gate[6];
  char arr_term[5];
  char arr_gate[6];
  char belt[6];
  char aircraft[24];
  char reg[10];
  char seat[6];
  char distance[12];
  char city[16];     // arrival city, for the weather line
  int32_t dep_sched;
  int32_t dep_est;  // 0 when there is no live estimate
  int32_t arr_sched;
  int32_t arr_est;
  uint8_t status;   // FlightStatus reported by the phone
  bool live;        // true when live data was fetched
  int8_t wx_temp;   // weather at the destination around landing
  uint8_t wx_icon;  // WeatherIcon; WX_NONE when unknown
  bool wx_day;
} Flight;

extern Flight g_flights[MAX_FLIGHTS];
extern int g_count;
extern time_t g_sync_time;
extern bool g_syncing;
extern char g_message[80];
extern char g_toast[48];
extern time_t g_toast_until;

typedef void (*DataChangedHandler)(void);

void data_init(DataChangedHandler handler);
void data_deinit(void);
void data_send(int cmd, const char *flight_id);

time_t flight_dep(const Flight *f);
time_t flight_arr(const Flight *f);
FlightStatus flight_status(const Flight *f, time_t now);
int data_next_index(time_t now);
int data_index_for_hash(uint32_t hash);
uint32_t id_hash(const char *s);
