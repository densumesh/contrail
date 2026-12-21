// Destination weather around landing time, from Open-Meteo (free, no key).

// Must match WeatherIcon in src/c/data.h.
var WX = { NONE: 0, CLEAR: 1, PARTLY: 2, CLOUDY: 3, FOG: 4, RAIN: 5, SNOW: 6, STORM: 7 };

// WMO weather interpretation codes -> icon.
function iconFor(code) {
  if (code === 0) return WX.CLEAR;
  if (code === 1 || code === 2) return WX.PARTLY;
  if (code === 3) return WX.CLOUDY;
  if (code === 45 || code === 48) return WX.FOG;
  if ((code >= 51 && code <= 67) || (code >= 80 && code <= 82)) return WX.RAIN;
  if ((code >= 71 && code <= 77) || code === 85 || code === 86) return WX.SNOW;
  if (code >= 95) return WX.STORM;
  return WX.CLOUDY;
}

function load(key, def) {
  try { var v = JSON.parse(localStorage.getItem(key)); return v === null ? def : v; } catch (e) { return def; }
}

// cb(null, {temp, icon, day}) or cb(null, null) when there's nothing to show.
function at(lat, lon, when, units, cb) {
  var now = Date.now() / 1000;
  // Forecasts only reach 16 days ahead; after landing, show what it's like now.
  if (when > now + 15 * 86400) return cb(null, null);
  var target = Math.max(when, now);
  var hour = Math.floor(target / 3600) * 3600;
  var key = [lat.toFixed(2), lon.toFixed(2), hour, units].join(',');
  var cache = load('contrail-wx', {});
  if (cache[key] && now - cache[key].at < 3600) return cb(null, cache[key].wx);

  var url = 'https://api.open-meteo.com/v1/forecast?latitude=' + lat + '&longitude=' + lon +
    '&hourly=temperature_2m,weather_code,is_day&timeformat=unixtime&forecast_days=16' +
    '&temperature_unit=' + (units === 'km' ? 'celsius' : 'fahrenheit');
  var xhr = new XMLHttpRequest();
  xhr.open('GET', url, true);
  xhr.timeout = 15000;
  xhr.onload = function () {
    if (xhr.status !== 200) return cb('weather ' + xhr.status);
    var h;
    try { h = JSON.parse(xhr.responseText).hourly; } catch (e) { return cb('weather parse'); }
    if (!h || !h.time || !h.time.length) return cb(null, null);
    var best = 0;
    for (var i = 1; i < h.time.length; i++) {
      if (Math.abs(h.time[i] - target) < Math.abs(h.time[best] - target)) best = i;
    }
    var wx = {
      temp: Math.round(h.temperature_2m[best]),
      icon: iconFor(h.weather_code[best]),
      day: h.is_day[best] === 1
    };
    // Keep the cache small: drop entries older than a day.
    Object.keys(cache).forEach(function (k) { if (now - cache[k].at > 86400) delete cache[k]; });
    cache[key] = { at: now, wx: wx };
    localStorage.setItem('contrail-wx', JSON.stringify(cache));
    cb(null, wx);
  };
  xhr.onerror = xhr.ontimeout = function () { cb('weather network'); };
  xhr.send();
}

// Adds wx to each flight that has destination coordinates, one request at a time.
function addTo(flights, units, cb) {
  var i = 0;
  (function next() {
    if (i >= flights.length) return cb(flights);
    var f = flights[i++];
    var arr = f.arrEst || f.arrSched;
    if (f.destLat == null || f.destLon == null || Date.now() / 1000 > arr + 6 * 3600) return next();
    at(f.destLat, f.destLon, arr, units, function (err, wx) {
      if (err) console.log('Contrail: ' + err);
      if (wx) f.wx = wx;
      next();
    });
  })();
}

module.exports = { addTo: addTo, WX: WX };
