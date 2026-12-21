# Contrail

Your Flighty trips on a Pebble, designed for the Pebble Round 2 (260×260 round colour
screen) and also built for the Time 2, Pebble 2 Duo, Time, Time Steel and Time Round.

![Screens](docs/screens.png)

## What it does

- **Trips:** the home screen lists your flights, with the next one highlighted in a band
  coloured by status: green on time, amber delayed, blue in the air, red cancelled, grey
  with no live data.
- **Four pages per flight:**
  - **Overview:** status, route, a track showing how far along the flight is, and a big
    countdown (boards in, departs in, lands in).
  - **Departure:** time with what it was before a delay, estimated boarding, and gate.
  - **Arrival:** time, gate, and baggage claim or the weather.
  - **Aircraft:** type, tail number, distance, and your seat if you've added one
    (otherwise the flight time).
- **Big numbers** use Pebble's LECO digits; seat letters are drawn to match.
- **Destination weather:** the forecast for the hour you land, from Open-Meteo.
- **Timeline:** a departure pin with "leave for the airport" and "boarding soon"
  reminders, plus an arrival pin. Pins update, with a notification, when the gate or
  time changes.
- **Offline:** the last sync is stored on the watch, and the screens keep moving
  through each flight's phases on the clock.

## Controls

| Input | Trips | Flight |
|---|---|---|
| Up / Down | Choose a flight | Previous or next page |
| Select | Open the flight | Actions (refresh, pin, hide) |
| Hold Select | Actions | |
| Back | Exit | Back to Trips |
| Tap / swipe (Round 2, Time 2) | | Tap: next page; swipe: change page |

Opening Contrail from a timeline pin, or from the reminder 3 hours and 1 hour before
departure, goes straight to that flight.

## How syncing works

Flighty has no public API, so Contrail reads Flighty's **Calendar Export**:

1. In Flighty, go to Settings, then Calendar Export, and send flights to a calendar used
   only for flights (for example a new iCloud calendar called "Flights").
2. In the iPhone Calendar app, make that calendar public and copy its link.
3. Open Contrail's settings in the Pebble app and paste the link.

Anyone with the link can see those flights, so keep it private.

For gates, terminals, delays, baggage claim, aircraft and weather, add a
[FlightAware AeroAPI](https://flightaware.com/commercial/aeroapi/) key in settings. The
Personal tier has no monthly fee and includes $5 of free queries a month. Each flight
lookup costs half a cent, plus 1.5 cents the first time a destination airport is looked up
for weather. Contrail stops at $4.50 a month, so it stays inside the free credit. Without
a key you'll see Flighty's scheduled times only.

AeroAPI only knows flights from 2 days ahead, so live data starts 2 days before each
departure. It refreshes more often as departure nears (every 10 minutes in the last 6
hours).

Flighty's calendar doesn't include your seat, so add it to a flight yourself if you want
it shown.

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
empty screen of the high-density Round 2 and Time 2, the 25×25 set inline next to text. The moon is
original, drawn in the same style.

## Layout

- `src/c/contrail.c`: Trips list, flight pages, input, band animation
- `src/c/draw.c`: drawing helpers (band, track, rows, LECO numbers and seat letters), formatting
- `src/c/glyph.c`: glyph renderer (fill plus outline, on the artwork's pixel grid)
- `src/c/data.c`: flight storage, phone messages, wakeups
- `src/pkjs/index.js`: sync loop, caching, messages to the watch
- `src/pkjs/ics.js`: Flighty calendar parsing
- `src/pkjs/aeroapi.js`: live flight data (FlightAware AeroAPI) and the monthly spend cap
- `src/pkjs/weather.js`: Open-Meteo forecast at landing
- `src/pkjs/timeline.js`: timeline pins
- `src/pkjs/config.js`: settings page (Clay)
