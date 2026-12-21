// Live flight data from AeroDataBox (via RapidAPI), with the user's own key.

var HOST = 'aerodatabox.p.rapidapi.com';

// Must match FlightStatus in src/c/data.h.
var ST = { UNKNOWN: 0, SCHEDULED: 1, DELAYED: 2, BOARDING: 3, DEPARTED: 4, LANDED: 5, CANCELLED: 6, DIVERTED: 7 };

var STATUS_MAP = {
  Expected: ST.SCHEDULED, CheckIn: ST.SCHEDULED, Boarding: ST.BOARDING, GateClosed: ST.BOARDING,
  Departed: ST.DEPARTED, EnRoute: ST.DEPARTED, Approaching: ST.DEPARTED, Delayed: ST.DELAYED,
  Arrived: ST.LANDED, Canceled: ST.CANCELLED, CanceledUncertain: ST.CANCELLED,
  Diverted: ST.DIVERTED, Unknown: ST.UNKNOWN
};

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

// The API wants the departure airport's local date, which a UTC feed doesn't
// tell us, so try the likely candidates in order.
function candidateDates(trip) {
  var dates = [];
  function add(x) { if (dates.indexOf(x) < 0) dates.push(x); }
  var dep = new Date(trip.depSched * 1000);
  if (trip.feedDate && !trip.feedDateIsUtc) add(trip.feedDate);
  add(ymd(dep));
  add(ymdUtc(dep));
  if (trip.source === 'extra') return [trip.feedDate];
  return dates;
}

function request(key, number, date, cb) {
  var url = 'https://' + HOST + '/flights/number/' + encodeURIComponent(number.replace(/\s+/g, '')) +
    '/' + date + '?withAircraftImage=false&withLocation=true';
  var xhr = new XMLHttpRequest();
  xhr.open('GET', url, true);
  xhr.setRequestHeader('X-RapidAPI-Key', key);
  xhr.setRequestHeader('X-RapidAPI-Host', HOST);
  xhr.timeout = 20000;
  xhr.onload = function () {
    if (xhr.status === 200) {
      try { return cb(null, JSON.parse(xhr.responseText) || []); } catch (e) { return cb(null, []); }
    }
    if (xhr.status === 204 || xhr.status === 404) return cb(null, []);
    if (xhr.status === 401 || xhr.status === 403) return cb('key');
    if (xhr.status === 429) return cb('quota');
    cb('http ' + xhr.status);
  };
  xhr.onerror = xhr.ontimeout = function () { cb('network'); };
  xhr.send();
}

function pick(list, trip) {
  var best = null, bestScore = Infinity;
  list.forEach(function (f) {
    var d = f.departure || {};
    var iata = d.airport && d.airport.iata;
    if (trip.orig && iata && iata !== trip.orig) return;
    var t = toUnix(d.scheduledTime) || toUnix(d.scheduledTimeUtc);
    var score = trip.source === 'extra' ? 0 : Math.abs(t - trip.depSched);
    if (score < bestScore) { best = f; bestScore = score; }
  });
  // A calendar trip should be within a day of what the API reports.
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

// Flatten an API record into the fields the watch shows.
function extract(f, units) {
  var d = f.departure || {}, a = f.arrival || {};
  return {
    number: f.number || '',
    orig: (d.airport && d.airport.iata) || '',
    dest: (a.airport && a.airport.iata) || '',
    depSched: toUnix(d.scheduledTime) || toUnix(d.scheduledTimeUtc),
    depEst: toUnix(d.revisedTime) || toUnix(d.predictedTime) || toUnix(d.runwayTime),
    arrSched: toUnix(a.scheduledTime) || toUnix(a.scheduledTimeUtc),
    arrEst: toUnix(a.revisedTime) || toUnix(a.predictedTime) || toUnix(a.runwayTime),
    depTerm: d.terminal || '', depGate: d.gate || '',
    arrTerm: a.terminal || '', arrGate: a.gate || '', belt: a.baggageBelt || '',
    status: STATUS_MAP[f.status] !== undefined ? STATUS_MAP[f.status] : ST.UNKNOWN,
    aircraft: shortModel(f.aircraft && f.aircraft.model),
    reg: (f.aircraft && f.aircraft.reg) || '',
    distance: fmtDistance(f.greatCircleDistance, units),
    city: (a.airport && (a.airport.municipalityName || a.airport.shortName)) || '',
    destLat: a.airport && a.airport.location ? a.airport.location.lat : null,
    destLon: a.airport && a.airport.location ? a.airport.location.lon : null
  };
}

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

module.exports = { lookup: lookup, ST: ST };
