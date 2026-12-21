// Contrail phone side: Flighty calendar -> live data -> watch + timeline.

var Clay = require('@rebble/clay');
var clayConfig = require('./config');
var ics = require('./ics');
var aeroapi = require('./aeroapi');
var adb = require('./aerodatabox');
var timeline = require('./timeline');
var demo = require('./demo');
var weather = require('./weather');

var clay = new Clay(clayConfig, null, { autoHandleEvents: false });

// Must match the enum in src/c/data.h.
var CMD = { BEGIN: 1, FLIGHT: 2, END: 3, ERROR: 4, TOAST: 5, SYNCING: 6, REFRESH: 10, PIN: 11, HIDE: 12 };
var MAX_FLIGHTS = 8;
var MIN = 60, HR = 3600;

// ---- storage ----------------------------------------------------------------

function load(key, def) {
  try { var v = JSON.parse(localStorage.getItem(key)); return v === null ? def : v; } catch (e) { return def; }
}
function save(key, v) { localStorage.setItem(key, JSON.stringify(v)); }

function settings() {
  var s = load('contrail-settings', {});
  return {
    icsUrl: s.ICS_URL || '',
    apiKey: (s.API_KEY || '').trim(),
    adbKey: (s.ADB_KEY || '').trim(),
    extra: s.EXTRA_FLIGHTS || '',
    timelineOn: s.TIMELINE_ON !== false,
    leaveMin: +s.LEAVE_MIN || 120,
    units: s.UNITS || 'mi',
    demo: !!s.DEMO
  };
}

// ---- watch messaging (one message at a time, with retries) --------------------

var queue = [], sending = false, retries = 0;

function send(msg) { queue.push(msg); pump(); }

function pump() {
  if (sending || !queue.length) return;
  sending = true;
  Pebble.sendAppMessage(queue[0], function () {
    queue.shift(); sending = false; retries = 0; pump();
  }, function () {
    sending = false;
    if (++retries > 3) { queue.shift(); retries = 0; }
    setTimeout(pump, 400);
  });
}

function trunc(s, n) { s = s || ''; return s.length > n ? s.slice(0, n) : s; }

function sendFlights(flights) {
  send({ CMD: CMD.BEGIN, COUNT: flights.length });
  flights.forEach(function (f, i) {
    send({
      CMD: CMD.FLIGHT, IDX: i,
      FL_ID: trunc(f.id, 23), NUMBER: trunc(f.number, 9),
      ORIG: trunc(f.orig || '---', 3), DEST: trunc(f.dest || '---', 3),
      DEP_SCHED: f.depSched, DEP_EST: f.depEst || 0,
      ARR_SCHED: f.arrSched, ARR_EST: f.arrEst || 0,
      DEP_TERM: trunc(f.depTerm, 4), DEP_GATE: trunc(f.depGate, 5),
      ARR_TERM: trunc(f.arrTerm, 4), ARR_GATE: trunc(f.arrGate, 5), BELT: trunc(f.belt, 5),
      STATUS: f.status || 0,
      AIRCRAFT: trunc(f.aircraft, 23), REG: trunc(f.reg, 9),
      SEAT: trunc(f.seat, 5), DISTANCE: trunc(f.distance, 11),
      CITY: trunc(f.city, 15),
      WX_ICON: f.wx ? f.wx.icon : 0,
      WX_TEMP: f.wx ? Math.max(-99, Math.min(127, f.wx.temp)) : 0,
      WX_DAY: f.wx && f.wx.day ? 1 : 0
    });
  });
  send({ CMD: CMD.END, SYNC_TIME: Math.floor(Date.now() / 1000) });
}

function sendError(msg) { send({ CMD: CMD.ERROR, MSG: trunc(msg, 79) }); }
function toast(msg) { send({ CMD: CMD.TOAST, MSG: trunc(msg, 47) }); }

// ---- live data cache ------------------------------------------------------------

// How stale live data may get, based on where the flight is in its day.
function maxAge(f, now) {
  var dep = f.depEst || f.depSched, arr = f.arrEst || f.arrSched;
  if (now > arr + HR) return Infinity;      // done
  if (now > dep) return 15 * MIN;           // in the air
  var until = dep - now;
  if (until < 6 * HR) return 10 * MIN;
  if (until < 24 * HR) return 2 * HR;
  if (until < 72 * HR) return 6 * HR;
  return 12 * HR;
}

function tripId(t) {
  var d = new Date(t.depSched * 1000);
  var mm = d.getMonth() + 1, dd = d.getDate();
  return t.number.replace(/\s+/g, '') + '-' + d.getFullYear() + (mm < 10 ? '0' : '') + mm + (dd < 10 ? '0' : '') + dd;
}

function merge(trip, live) {
  var f = {};
  for (var k in trip) f[k] = trip[k];
  if (live) {
    for (var j in live) if (j !== 'scheduleOnly' && (live[j] || live[j] === 0)) f[j] = live[j];
    // Timetable data from AeroDataBox fills in details but isn't live status.
    if (!live.scheduleOnly) f.live = true;
  }
  return f;
}

// FlightAware AeroAPI sees flights from 2 days out; before that, AeroDataBox's
// timetable fills in the route, terminal, aircraft and destination for weather.
var AEROAPI_AHEAD = 2 * 24 * HR;

function source(trip, s, now) {
  var far = trip.depSched - now > AEROAPI_AHEAD;
  if (far) return s.adbKey ? 'adb' : null;
  return s.apiKey ? 'aeroapi' : null;
}

// Timetables barely change: check far-off flights every few days, then daily.
function scheduleAge(trip, now) {
  return trip.depSched - now > 7 * 24 * HR ? 3 * 24 * HR : 24 * HR;
}

function enrich(trips, s, force, cb) {
  var cache = load('contrail-live', {});
  var now = Date.now() / 1000;
  var out = [], problems = {};
  var i = 0;
  (function next() {
    if (i >= trips.length) {
      // Forget cache entries for flights that are gone.
      var keep = {};
      out.forEach(function (f) { if (cache[f.id]) keep[f.id] = cache[f.id]; });
      save('contrail-live', keep);
      return cb(out, problems);
    }
    var trip = trips[i++];
    var c = cache[trip.id];
    var src = source(trip, s, now);
    var age = c ? now - c.at : Infinity;
    // A flight that just came into AeroAPI's range needs live data, not the timetable.
    if (c && c.src !== src) age = Infinity;
    var limit = src === 'adb'
      ? (force ? 30 * MIN : scheduleAge(trip, now))
      : (force ? 2 * MIN : maxAge(c ? merge(trip, c.data) : trip, now));
    if (!src || problems[src] || age < limit) {
      out.push(merge(trip, c && c.data));
      return next();
    }
    var api = src === 'adb' ? adb : aeroapi;
    api.lookup(src === 'adb' ? s.adbKey : s.apiKey, trip, s.units, function (err, live) {
      if (err) {
        console.log('Contrail: ' + src + ' ' + trip.number + ': ' + err);
        // Stop asking this source this round; 'rate' clears on the next sync.
        if (err === 'key' || err === 'quota' || err === 'rate') problems[src] = err;
      } else {
        cache[trip.id] = { at: now, data: live, src: src };
      }
      out.push(merge(trip, err ? (c && c.data) : live));
      next();
    });
  })();
}

// ---- sync -----------------------------------------------------------------------

var busy = false, again = false, lastFlights = [];

function gatherTrips(s, cb) {
  if (s.demo) return cb(null, demo());
  var extras = (s.apiKey || s.adbKey) ? ics.parseExtra(s.extra) : [];
  if (!s.icsUrl) return cb(extras.length ? null : 'nolink', extras);
  ics.fetchTrips(s.icsUrl, function (err, trips) {
    cb(err, (trips || []).concat(extras));
  });
}

function sync(force) {
  if (busy) { again = again || force || 'soft'; return; }
  busy = true;
  send({ CMD: CMD.SYNCING });
  var s = settings();

  gatherTrips(s, function (err, trips) {
    if (err === 'nolink') {
      sendError('Add your Flighty calendar link in the Contrail settings on your phone');
      return done();
    }
    if (err && !trips.length) {
      sendError(err);
      return done();
    }
    var hidden = load('contrail-hidden', []);
    var now = Date.now() / 1000;
    trips.forEach(function (t) { if (!t.id) t.id = tripId(t); });
    var seen = {};
    trips = trips.filter(function (t) {
      if (seen[t.id] || hidden.indexOf(t.id) >= 0) return false;
      seen[t.id] = true;
      return (t.arrEst || t.arrSched) > now - 6 * HR && t.depSched < now + 60 * 24 * HR;
    }).sort(function (a, b) { return a.depSched - b.depSched; }).slice(0, MAX_FLIGHTS);

    var finish = function (flights, problem) {
      weather.addTo(flights, s.units, function () { deliver(flights, problem); });
    };
    var deliver = function (flights, problem) {
      lastFlights = flights;
      sendFlights(flights);
      problem = problem || {};
      if (problem.aeroapi === 'key') toast('FlightAware key was rejected');
      else if (problem.adb === 'key') toast('AeroDataBox key was rejected');
      else if (problem.aeroapi === 'quota') toast('Monthly AeroAPI budget used');
      else if (problem.adb === 'quota') toast('AeroDataBox monthly limit used');
      if (s.timelineOn && !s.demo) {
        timeline.sync(flights, s, false, function (e) { if (e) console.log('Contrail: ' + e); });
      }
      done();
    };
    if (s.demo) finish(trips, null);
    else enrich(trips, s, force === true, finish);
  });
}

function done() {
  busy = false;
  if (again) { var f = again === true; again = false; sync(f); }
}

// ---- events ---------------------------------------------------------------------

Pebble.addEventListener('ready', function () {
  sync(false);
});

Pebble.addEventListener('appmessage', function (e) {
  var p = e.payload || {};
  var cmd = p.CMD;
  var id = p.FL_ID;
  if (cmd === CMD.REFRESH) {
    sync(true);
  } else if (cmd === CMD.PIN) {
    var f = lastFlights.filter(function (x) { return x.id === id; })[0];
    if (!f) return;
    if (settings().demo) return toast('Demo flights aren\'t pinned');
    timeline.sync([f], settings(), true, function (err) {
      toast(err ? 'Couldn\'t pin ' + f.number : 'Pinned ' + f.number);
    });
  } else if (cmd === CMD.HIDE) {
    var hidden = load('contrail-hidden', []);
    if (hidden.indexOf(id) < 0) hidden.push(id);
    save('contrail-hidden', hidden.slice(-50));
    timeline.remove(id);
    sync(false);
  }
});

Pebble.addEventListener('showConfiguration', function () {
  Pebble.openURL(clay.generateUrl());
});

Pebble.addEventListener('webviewclosed', function (e) {
  if (!e || !e.response) return;
  var raw = clay.getSettings(e.response, false);
  var s = {};
  Object.keys(raw).forEach(function (k) {
    var v = raw[k];
    s[k] = v && typeof v === 'object' && 'value' in v ? v.value : v;
  });
  var prev = settings();
  if (s.UNHIDE) save('contrail-hidden', []);
  delete s.UNHIDE;  // a one-off action, not a setting
  save('contrail-settings', s);
  var now = settings();
  // A new calendar or key means cached live data may not match any more.
  if (prev.icsUrl !== now.icsUrl || prev.apiKey !== now.apiKey || prev.adbKey !== now.adbKey ||
      prev.units !== now.units) {
    save('contrail-live', {});
  }
  sync(true);
});
