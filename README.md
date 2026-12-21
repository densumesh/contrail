# Contrail

Your Flighty trips on a Pebble, designed for the Pebble Round 2 (260×260 round colour
screen) and also built for the Time 2, Pebble 2 Duo, Time, Time Steel and Time Round.

![Screens](docs/screens.png)

## What it does

- **Glance:** the next flight with a progress ring around the edge. The ring counts down
  the last 24 hours before departure, then fills from takeoff to landing, with a bead
  riding the end of the arc. The ring and status pill are colour-coded: green on time,
  amber delayed, blue in the air, red cancelled.
- **Details:** departure, arrival and aircraft pages with gate, terminal, scheduled and
  estimated times, baggage belt, seat, registration and distance.
- **Destination weather:** the forecast for the hour you land, from Open-Meteo.
- **Timeline:** a departure pin with "leave for the airport" and "boarding soon"
  reminders, plus an arrival pin. Pins update, with a notification, when the gate or
  time changes.
- **Offline:** the last sync is stored on the watch, and the screens keep moving
  through each flight's phases on the clock.

## Controls

| Input | Glance | Details |
|---|---|---|
| Up / Down | Previous or next flight | Previous or next page |
| Select | Open details | Back to glance |
| Hold Select | Actions (refresh, pin, hide) | Actions |
| Back | Flight list | Back to glance |
| Tap / swipe (Round 2, Time 2) | Tap: details; swipe: change flight | Tap or swipe: change page |

## How syncing works

Flighty has no public API, so Contrail reads Flighty's **Calendar Export**:

1. In Flighty, go to Settings, then Calendar Export, and send flights to a calendar used
   only for flights (for example a new iCloud calendar called "Flights").
2. In the iPhone Calendar app, make that calendar public and copy its link.
3. Open Contrail's settings in the Pebble app and paste the link.

Anyone with the link can see those flights, so keep it private.

For gates, delays, belts, aircraft and weather, add a free
[AeroDataBox](https://rapidapi.com/aedbx-aedbx/api/aerodatabox) key from RapidAPI in
settings. Without one you'll see Flighty's scheduled times only. Live data is refreshed
more often as departure nears (every 10 minutes in the last 6 hours), so a free plan
lasts.

The phone side only runs while the app is open. To keep timeline pins fresh, the watch
also opens Contrail 3 hours and 1 hour before each departure.

## Building

```bash
uv tool install pebble-tool
pebble sdk install latest
pebble build
pebble install --emulator gabbro
```

## Icons

The plane and weather glyphs are Pebble's own timeline icons from
[pebble-dev/iconography](https://github.com/pebble-dev/iconography) (Apache License 2.0,
see `third_party/pebble-iconography`). They're stored as point tables in
`src/c/glyph_data.h` and drawn at their native pixel sizes: the 50×50 plane on the
high-density Round 2 and Time 2 screens, the 25×25 set inline next to text. The moon is
original, drawn in the same style.

## Layout

- `src/c/contrail.c`: windows, input, animations
- `src/c/draw.c`: drawing helpers, formatting
- `src/c/glyph.c`: glyph renderer (fill plus outline, on the artwork's pixel grid)
- `src/c/data.c`: flight storage, phone messages, wakeups
- `src/pkjs/index.js`: sync loop, caching, messages to the watch
- `src/pkjs/ics.js`: Flighty calendar parsing
- `src/pkjs/aerodatabox.js`: live flight data
- `src/pkjs/weather.js`: Open-Meteo forecast at landing
- `src/pkjs/timeline.js`: timeline pins
- `src/pkjs/config.js`: settings page (Clay)
