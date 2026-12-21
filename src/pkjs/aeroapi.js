// Live flight data from FlightAware AeroAPI (v4), with the user's own key.
// Personal tier: billed per result set, with a free monthly credit, so every
// call goes through a monthly spend cap (see budget below).

var BASE = 'https://aeroapi.flightaware.com/aeroapi';

// Must match FlightStatus in src/c/data.h.
var ST = { UNKNOWN: 0, SCHEDULED: 1, DELAYED: 2, BOARDING: 3, DEPARTED: 4, LANDED: 5, CANCELLED: 6, DIVERTED: 7 };

// ---- monthly spend cap -------------------------------------------------------------
// Prices from FlightAware's pricing page (Dec 2026), in tenths of a cent.
var COST = { flights: 5, airport: 15 };
var CAP = 4500;  // $4.50: stays inside the $5 free credit
var USAGE_KEY = 'contrail-aeroapi-usage';

function month() {
  var d = new Date();
  return d.getUTCFullYear() + '-' + (d.getUTCMonth() + 1);
}

function usage() {
  var u;
  try { u = JSON.parse(localStorage.getItem(USAGE_KEY)); } catch (e) { u = null; }
  return u && u.month === month() ? u : { month: month(), spent: 0 };
}

function charge(kind) {
  var u = usage();
  if (u.spent + COST[kind] > CAP) return false;
  u.spent += COST[kind];
  localStorage.setItem(USAGE_KEY, JSON.stringify(u));
  return true;
}

// ---- requests --------------------------------------------------------------------

function get(key, kind, path, cb) {
  if (!charge(kind)) return cb('quota');
  var xhr = new XMLHttpRequest();
  xhr.open('GET', BASE + path, true);
  xhr.setRequestHeader('x-apikey', key);
  xhr.setRequestHeader('Accept', 'application/json');
  xhr.timeout = 20000;
  xhr.onload = function () {
    if (xhr.status === 200) {
      try { return cb(null, JSON.parse(xhr.responseText)); } catch (e) { return cb('bad json'); }
    }
    if (xhr.status === 404 || xhr.status === 400) return cb(null, null);
    if (xhr.status === 401 || xhr.status === 403) return cb('key');
    if (xhr.status === 429) return cb('rate');
    cb('http ' + xhr.status);
  };
  xhr.onerror = xhr.ontimeout = function () { cb('network'); };
  xhr.send();
}

function iso(t) { return new Date(t * 1000).toISOString().replace(/\.\d{3}Z$/, 'Z'); }

function toUnix(s) {
  var ms = s ? Date.parse(s) : NaN;
  return isNaN(ms) ? 0 : Math.floor(ms / 1000);
}

// AeroAPI only answers for flights from 10 days ago to 2 days ahead.
function window_(trip) {
  var now = Math.floor(Date.now() / 1000);
  var start = Math.max(trip.depSched - 14 * 3600, now - 10 * 86400 + 60);
  var end = Math.min(trip.depSched + 14 * 3600, now + 2 * 86400 - 60);
  return end > start ? { start: start, end: end } : null;
}

function pick(list, trip) {
  var best = null, bestScore = Infinity;
  (list || []).forEach(function (f) {
    var o = f.origin && f.origin.code_iata;
    if (trip.orig && o && o !== trip.orig) return;
    var score = Math.abs(toUnix(f.scheduled_out || f.scheduled_off) - trip.depSched);
    if (score < bestScore) { best = f; bestScore = score; }
  });
  if (best && trip.source !== 'extra' && bestScore > 14 * 3600) return null;
  return best;
}

// ---- turning a flight record into what the watch shows ---------------------------

function status(f) {
  if (f.cancelled) return ST.CANCELLED;
  if (f.diverted) return ST.DIVERTED;
  if (f.actual_on || f.actual_in) return ST.LANDED;
  if (f.actual_off || f.actual_out) return ST.DEPARTED;
  var late = f.departure_delay ||
    (toUnix(f.estimated_out) && toUnix(f.scheduled_out) ? toUnix(f.estimated_out) - toUnix(f.scheduled_out) : 0);
  if (late >= 600) return ST.DELAYED;
  return f.scheduled_out ? ST.SCHEDULED : ST.UNKNOWN;
}

// ICAO type codes -> the names people know. Anything else shows its code.
var TYPES = {
  A19N: 'A319neo', A20N: 'A320neo', A21N: 'A321neo', A318: 'A318', A319: 'A319', A320: 'A320',
  A321: 'A321', A332: 'A330-200', A333: 'A330-300', A339: 'A330-900', A343: 'A340-300',
  A359: 'A350-900', A35K: 'A350-1000', A388: 'A380', BCS1: 'A220-100', BCS3: 'A220-300',
  B712: '717', B737: '737-700', B738: '737-800', B739: '737-900', B37M: '737 MAX 7',
  B38M: '737 MAX 8', B39M: '737 MAX 9', B3XM: '737 MAX 10', B752: '757-200', B753: '757-300',
  B762: '767-200', B763: '767-300', B764: '767-400', B772: '777-200', B77L: '777-200LR',
  B77W: '777-300ER', B778: '777-8', B779: '777-9', B744: '747-400', B748: '747-8',
  B788: '787-8', B789: '787-9', B78X: '787-10', E170: 'E170', E75L: 'E175', E75S: 'E175',
  E190: 'E190', E195: 'E195', E290: 'E190-E2', E295: 'E195-E2', CRJ2: 'CRJ-200',
  CRJ7: 'CRJ-700', CRJ9: 'CRJ-900', DH8D: 'Dash 8-400', AT76: 'ATR 72-600', AT75: 'ATR 72-500'
};

function fmtDistance(miles, units) {
  if (!miles) return '';
  var v = units === 'km' ? miles * 1.609344 : miles;
  return String(Math.round(v)).replace(/\B(?=(\d{3})+(?!\d))/g, ',') + ' ' + units;
}

function extract(f, units) {
  var o = f.origin || {}, d = f.destination || {};
  var num = f.ident_iata ? f.ident_iata.replace(/^([A-Z0-9]{2})(\d+)$/, '$1 $2') : '';
  return {
    number: num,
    orig: o.code_iata || '',
    dest: d.code_iata || '',
    depSched: toUnix(f.scheduled_out) || toUnix(f.scheduled_off),
    depEst: toUnix(f.actual_out) || toUnix(f.estimated_out),
    arrSched: toUnix(f.scheduled_in) || toUnix(f.scheduled_on),
    arrEst: toUnix(f.actual_in) || toUnix(f.estimated_in) || toUnix(f.estimated_on),
    depTerm: f.terminal_origin || '', depGate: f.gate_origin || '',
    arrTerm: f.terminal_destination || '', arrGate: f.gate_destination || '',
    belt: f.baggage_claim || '',
    status: status(f),
    aircraft: TYPES[f.aircraft_type] || f.aircraft_type || '',
    reg: f.registration || '',
    distance: fmtDistance(f.route_distance, units),
    city: d.city || '',
    destCode: d.code || d.code_icao || d.code_iata || ''
  };
}

// Airport coordinates (for weather) never change, so they're fetched once each.
var AIRPORTS_KEY = 'contrail-airports';

function airport(key, code, cb) {
  var all;
  try { all = JSON.parse(localStorage.getItem(AIRPORTS_KEY)) || {}; } catch (e) { all = {}; }
  if (!code) return cb(null);
  if (all[code]) return cb(all[code]);
  get(key, 'airport', '/airports/' + encodeURIComponent(code), function (err, a) {
    if (err || !a || a.latitude == null) return cb(null);
    all[code] = { lat: a.latitude, lon: a.longitude };
    localStorage.setItem(AIRPORTS_KEY, JSON.stringify(all));
    cb(all[code]);
  });
}

// cb(err, live): live is null when AeroAPI has no matching flight (yet).
// Errors: 'key' (rejected), 'quota' (monthly cap hit), 'rate' (too many per minute).
function lookup(key, trip, units, cb) {
  var w = window_(trip);
  if (!w) return cb(null, null);  // too far ahead: AeroAPI can't see it yet
  var path = '/flights/' + encodeURIComponent(trip.number.replace(/\s+/g, '')) +
    '?ident_type=designator&max_pages=1&start=' + iso(w.start) + '&end=' + iso(w.end);
  get(key, 'flights', path, function (err, res) {
    if (err) return cb(err);
    var f = pick(res && res.flights, trip);
    if (!f) return cb(null, null);
    var live = extract(f, units);
    airport(key, live.destCode, function (pos) {
      if (pos) { live.destLat = pos.lat; live.destLon = pos.lon; }
      delete live.destCode;
      cb(null, live);
    });
  });
}

module.exports = { lookup: lookup, ST: ST, extract: extract, pick: pick, usage: usage, CAP: CAP };
