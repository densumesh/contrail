// Reads Flighty's Calendar Export (an .ics feed) and turns each event into a trip.

// Flighty wraps the route arrow in zero-width spaces ("PHX\u200B→\u200BSFO"), which
// \s doesn't match, so drop invisible format characters before parsing.
var INVISIBLE_RE = /[\u200B-\u200D\u2060\uFEFF]/g;

function unescapeText(v) {
  return v.replace(INVISIBLE_RE, '')
    .replace(/\\n/gi, '\n').replace(/\\,/g, ',').replace(/\\;/g, ';').replace(/\\\\/g, '\\');
}

function parseEvents(text) {
  var lines = text.replace(/\r\n/g, '\n').replace(/\n[ \t]/g, '').split('\n');
  var events = [];
  var cur = null;
  for (var i = 0; i < lines.length; i++) {
    var line = lines[i];
    if (line === 'BEGIN:VEVENT') {
      cur = {};
    } else if (line === 'END:VEVENT') {
      if (cur) events.push(cur);
      cur = null;
    } else if (cur) {
      var idx = line.indexOf(':');
      if (idx < 0) continue;
      var parts = line.slice(0, idx).split(';');
      var params = {};
      for (var p = 1; p < parts.length; p++) {
        var kv = parts[p].split('=');
        params[kv[0].toUpperCase()] = (kv[1] || '').replace(/"/g, '');
      }
      cur[parts[0].toUpperCase()] = { value: line.slice(idx + 1), params: params };
    }
  }
  return events;
}

// Offset (ms) of time zone `tz` at instant `ms`, using Intl when the phone has it.
function tzOffset(ms, tz) {
  try {
    var f = new Intl.DateTimeFormat('en-US', {
      timeZone: tz, hour12: false, year: 'numeric', month: '2-digit', day: '2-digit',
      hour: '2-digit', minute: '2-digit', second: '2-digit'
    });
    var map = {};
    f.formatToParts(new Date(ms)).forEach(function (x) { map[x.type] = x.value; });
    var asUtc = Date.UTC(+map.year, +map.month - 1, +map.day, +map.hour % 24, +map.minute, +map.second);
    return asUtc - Math.floor(ms / 1000) * 1000;
  } catch (e) {
    return -new Date(ms).getTimezoneOffset() * 60000;
  }
}

// Returns {t: unix seconds, date: 'YYYY-MM-DD' as written in the feed}.
function parseDate(prop) {
  if (!prop) return null;
  var m = /^(\d{4})(\d{2})(\d{2})(?:T(\d{2})(\d{2})(\d{2})?(Z)?)?$/.exec(prop.value.trim());
  if (!m) return null;
  var y = +m[1], mo = +m[2] - 1, d = +m[3], h = +(m[4] || 0), mi = +(m[5] || 0), s = +(m[6] || 0);
  var ms;
  if (m[7]) {
    ms = Date.UTC(y, mo, d, h, mi, s);
  } else if (prop.params.TZID) {
    var tz = prop.params.TZID.replace(/^\//, '');
    var guess = Date.UTC(y, mo, d, h, mi, s);
    ms = guess - tzOffset(guess, tz);
    ms = guess - tzOffset(ms, tz); // settle across DST changes
  } else {
    ms = new Date(y, mo, d, h, mi, s).getTime();
  }
  return { t: Math.floor(ms / 1000), date: m[1] + '-' + m[2] + '-' + m[3], utc: !!m[7] };
}

var FLIGHT_RE = /\b([A-Z][A-Z0-9]|[0-9][A-Z])\s?(\d{1,4})\b/;
var ROUTE_RE = /\b([A-Z]{3})\s*(?:\u2192|\u2708\uFE0F?|->|\u2013|\u2014|-|to)\s*([A-Z]{3})\b/;
var SEAT_RE = /\bseat[:\s]+(\d{1,2}[A-K])\b/i;

function eventToTrip(ev) {
  var summary = ev.SUMMARY ? unescapeText(ev.SUMMARY.value) : '';
  var desc = ev.DESCRIPTION ? unescapeText(ev.DESCRIPTION.value) : '';
  var loc = ev.LOCATION ? unescapeText(ev.LOCATION.value) : '';
  var all = summary + '\n' + desc + '\n' + loc;

  var fm = FLIGHT_RE.exec(summary) || FLIGHT_RE.exec(desc);
  var start = parseDate(ev.DTSTART);
  if (!fm || !start) return null;
  var end = parseDate(ev.DTEND) || { t: start.t + 2 * 3600 };

  var rm = ROUTE_RE.exec(summary) || ROUTE_RE.exec(desc) || ROUTE_RE.exec(loc);
  var sm = SEAT_RE.exec(all);
  return {
    number: fm[1] + ' ' + fm[2],
    orig: rm ? rm[1] : '',
    dest: rm ? rm[2] : '',
    depSched: start.t,
    arrSched: end.t,
    feedDate: start.date,
    feedDateIsUtc: start.utc,
    seat: sm ? sm[1].toUpperCase() : '',
    source: 'calendar'
  };
}

function fetchTrips(url, cb) {
  url = url.trim().replace(/^webcals?:\/\//i, 'https://');
  var xhr = new XMLHttpRequest();
  xhr.open('GET', url, true);
  xhr.timeout = 20000;
  xhr.onload = function () {
    if (xhr.status !== 200) return cb('Calendar link returned ' + xhr.status);
    var trips = parseEvents(xhr.responseText).map(eventToTrip).filter(Boolean);
    cb(null, trips);
  };
  xhr.onerror = xhr.ontimeout = function () { cb('Couldn\'t reach your calendar'); };
  xhr.send();
}

// "UA1234 2026-12-22, BA112 2026-12-28"
function parseExtra(text) {
  var out = [];
  var re = /([A-Z0-9]{2})\s?(\d{1,4})\s+(\d{4})-(\d{2})-(\d{2})/gi;
  var m;
  while ((m = re.exec(text || ''))) {
    var noon = new Date(+m[3], +m[4] - 1, +m[5], 12).getTime() / 1000;
    out.push({
      number: m[1].toUpperCase() + ' ' + m[2],
      orig: '', dest: '',
      depSched: noon, arrSched: noon + 2 * 3600,
      feedDate: m[3] + '-' + m[4] + '-' + m[5],
      seat: '',
      source: 'extra'
    });
  }
  return out;
}

module.exports = { fetchTrips: fetchTrips, parseExtra: parseExtra, parseEvents: parseEvents, eventToTrip: eventToTrip };
