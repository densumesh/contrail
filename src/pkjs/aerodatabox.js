// Schedule data from AeroDataBox (via RapidAPI), for flights more than 2 days out:
// FlightAware AeroAPI can't see them yet, but AeroDataBox has airline timetables
// about a year ahead (route, times, terminal, planned aircraft, airport location).
// Its free plan is 400 units a month; a flight lookup costs 2 (even when empty).

var HOST = 'aerodatabox.p.rapidapi.com';
var UNITS_PER_CALL = 2;
var CAP = 360;  // units a month, leaving headroom under the free 400
var USAGE_KEY = 'contrail-adb-usage';

function month() {
  var d = new Date();
  return d.getUTCFullYear() + '-' + (d.getUTCMonth() + 1);
}

function usage() {
  var u;
  try { u = JSON.parse(localStorage.getItem(USAGE_KEY)); } catch (e) { u = null; }
  return u && u.month === month() ? u : { month: month(), spent: 0 };
}

function charge() {
  var u = usage();
  if (u.spent + UNITS_PER_CALL > CAP) return false;
  u.spent += UNITS_PER_CALL;
  localStorage.setItem(USAGE_KEY, JSON.stringify(u));
  return true;
}

function toUnix(x) {
  if (!x) return 0;
  var s = typeof x === 'string' ? x : x.utc;
  if (typeof s !== 'string') return 0;
  var ms = Date.parse(s.replace(' ', 'T'));
  return isNaN(ms) ? 0 : Math.floor(ms / 1000);
}

function ymd(d) {
  function p(n) { return (n < 10 ? '0' : '') + n; }
  return d.getFullYear() + '-' + p(d.getMonth() + 1) + '-' + p(d.getDate());
}

function ymdUtc(d) {
  function p(n) { return (n < 10 ? '0' : '') + n; }
  return d.getUTCFullYear() + '-' + p(d.getUTCMonth() + 1) + '-' + p(d.getUTCDate());
}

// The API wants the departure airport's local date. A calendar event with a time zone
// gives it directly; otherwise try the likely candidates.
function candidateDates(trip) {
  if (trip.source === 'extra') return [trip.feedDate];
  var dates = [];
  function add(x) { if (x && dates.indexOf(x) < 0) dates.push(x); }
  var dep = new Date(trip.depSched * 1000);
  if (trip.feedDate && !trip.feedDateIsUtc) return [trip.feedDate];
  add(ymd(dep));
  add(ymdUtc(dep));
  return dates;
}

function request(key, number, date, cb) {
  if (!charge()) return cb('quota');
  var url = 'https://' + HOST + '/flights/number/' + encodeURIComponent(number.replace(/\s+/g, '')) +
    '/' + date + '?dateLocalRole=Departure&withAircraftImage=false&withLocation=true';
  var xhr = new XMLHttpRequest();
  xhr.open('GET', url, true);
  xhr.setRequestHeader('X-RapidAPI-Key', key);
  xhr.setRequestHeader('X-RapidAPI-Host', HOST);
  xhr.timeout = 20000;
  xhr.onload = function () {
    if (xhr.status === 200) {
      try { return cb(null, JSON.parse(xhr.responseText) || []); } catch (e) { return cb(null, []); }
    }
    if (xhr.status === 204 || xhr.status === 404) return cb(null, []);  // doesn't fly that day
    if (xhr.status === 401 || xhr.status === 403) return cb('key');
    if (xhr.status === 429) return cb('quota');
    cb('http ' + xhr.status);
  };
  xhr.onerror = xhr.ontimeout = function () { cb('network'); };
  xhr.send();
}

// One flight number can be several legs, and the routing changes by season, so the
// trip's origin decides.
function pick(list, trip) {
  var best = null, bestScore = Infinity;
  (list || []).forEach(function (f) {
    var d = f.departure || {};
    var iata = d.airport && d.airport.iata;
    if (trip.orig && iata && iata !== trip.orig) return;
    var score = trip.source === 'extra' ? 0 : Math.abs(toUnix(d.scheduledTime) - trip.depSched);
    if (score < bestScore) { best = f; bestScore = score; }
  });
  if (best && trip.source !== 'extra' && bestScore > 20 * 3600) return null;
  return best;
}

function shortModel(m) {
  return (m || '').replace(/^(Boeing|Airbus|Embraer|Bombardier|McDonnell Douglas|ATR)\s+/i, '');
}

function fmtDistance(gcd, units) {
  if (!gcd) return '';
  var v = units === 'km' ? gcd.km : gcd.mile;
  if (!v) return '';
  return String(Math.round(v)).replace(/\B(?=(\d{3})+(?!\d))/g, ',') + ' ' + units;
}

// Schedule fields only: this far out there's no live status, gate or tail number, so
// the trip keeps showing as scheduled rather than "on time".
function extract(f, units) {
  var d = f.departure || {}, a = f.arrival || {};
  return {
    orig: (d.airport && d.airport.iata) || '',
    dest: (a.airport && a.airport.iata) || '',
    depSched: toUnix(d.scheduledTime),
    arrSched: toUnix(a.scheduledTime),
    depTerm: d.terminal || '',
    arrTerm: a.terminal || '',
    aircraft: shortModel(f.aircraft && f.aircraft.model),
    distance: fmtDistance(f.greatCircleDistance, units),
    city: (a.airport && (a.airport.municipalityName || a.airport.shortName)) || '',
    destLat: a.airport && a.airport.location ? a.airport.location.lat : null,
    destLon: a.airport && a.airport.location ? a.airport.location.lon : null,
    scheduleOnly: true
  };
}

// cb(err, data): data is null when the flight isn't in the timetable for that date.
// Errors: 'key' (rejected), 'quota' (monthly cap or plan limit).
function lookup(key, trip, units, cb) {
  var dates = candidateDates(trip);
  var i = 0;
  (function next() {
    if (i >= dates.length) return cb(null, null);
    request(key, trip.number, dates[i++], function (err, list) {
      if (err) return cb(err);
      var f = pick(list, trip);
      if (f) return cb(null, extract(f, units));
      next();
    });
  })();
}

module.exports = { lookup: lookup, extract: extract, pick: pick, usage: usage, CAP: CAP };
