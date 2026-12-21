// Timeline pins for each flight: a departure pin with reminders and an arrival pin.

var API = 'https://timeline-api.rebble.io/v1/user/pins/';
var ICON = 'system://images/SCHEDULED_FLIGHT';
var ST = require('./aerodatabox').ST;

var token = null;

function getToken(cb) {
  if (token) return cb(null, token);
  if (!Pebble.getTimelineToken) return cb('no timeline');
  Pebble.getTimelineToken(function (t) { token = t; cb(null, t); },
    function (e) { cb('token: ' + e); });
}

function call(method, id, body, cb) {
  getToken(function (err, t) {
    if (err) return cb && cb(err);
    var xhr = new XMLHttpRequest();
    xhr.open(method, API + encodeURIComponent(id), true);
    xhr.setRequestHeader('Content-Type', 'application/json');
    xhr.setRequestHeader('X-User-Token', t);
    xhr.onload = function () {
      if (cb) cb(xhr.status >= 200 && xhr.status < 300 ? null : 'pin ' + xhr.status + ' ' + xhr.responseText);
    };
    xhr.onerror = function () { if (cb) cb('pin network'); };
    xhr.send(body ? JSON.stringify(body) : null);
  });
}

function iso(t) { return new Date(t * 1000).toISOString(); }

function clock(t) {
  var d = new Date(t * 1000);
  var h = d.getHours(), m = d.getMinutes();
  return (h % 12 || 12) + ':' + (m < 10 ? '0' : '') + m + (h < 12 ? 'am' : 'pm');
}

function hash(s) {
  var h = 5381;
  for (var i = 0; i < s.length; i++) h = ((h << 5) + h + s.charCodeAt(i)) | 0;
  return h & 0x7fffffff;
}

function term(t) { return !t ? '' : (/^T/.test(t) || t.length > 2 ? t : 'T' + t); }

function buildPins(f, s) {
  var dep = f.depEst || f.depSched, arr = f.arrEst || f.arrSched;
  var now = Date.now() / 1000;
  var cancelled = f.status === ST.CANCELLED;
  var delay = f.depEst ? Math.round((f.depEst - f.depSched) / 60) : 0;

  var depLines = [];
  if (cancelled) depLines.push('Cancelled');
  else if (delay >= 10) depLines.push('Delayed ' + delay + 'm, now ' + clock(dep));
  var where = [term(f.depTerm), f.depGate && 'Gate ' + f.depGate].filter(Boolean).join(' · ');
  if (where) depLines.push(where);
  if (f.seat) depLines.push('Seat ' + f.seat);
  depLines.push('Arrives ' + f.dest + ' ' + clock(arr));

  var reminders = [];
  var leave = dep - (s.leaveMin || 120) * 60;
  if (!cancelled && leave > now) {
    reminders.push({
      time: iso(leave),
      layout: { type: 'genericReminder', tinyIcon: ICON, title: 'Leave for ' + f.orig,
        subtitle: f.number + ' departs ' + clock(dep) }
    });
  }
  if (!cancelled && dep - 40 * 60 > now) {
    reminders.push({
      time: iso(dep - 40 * 60),
      layout: { type: 'genericReminder', tinyIcon: ICON, title: 'Boarding soon',
        subtitle: f.depGate ? f.number + ' · Gate ' + f.depGate : f.number }
    });
  }

  var action = [{ title: 'Open Contrail', type: 'openWatchApp', launchCode: hash(f.id) }];
  var depPin = {
    id: 'contrail-' + f.id + '-dep',
    time: iso(dep),
    duration: Math.max(1, Math.round((arr - dep) / 60)),
    layout: {
      type: 'genericPin',
      title: (cancelled ? 'Cancelled: ' : '') + f.number,
      subtitle: f.orig + ' to ' + f.dest,
      tinyIcon: ICON,
      body: depLines.join('\n')
    },
    reminders: reminders,
    actions: action
  };

  var arrLines = [];
  var arrWhere = [term(f.arrTerm), f.arrGate && 'Gate ' + f.arrGate].filter(Boolean).join(' · ');
  if (arrWhere) arrLines.push(arrWhere);
  if (f.belt) arrLines.push('Bags on belt ' + f.belt);
  var arrPin = {
    id: 'contrail-' + f.id + '-arr',
    time: iso(arr),
    layout: {
      type: 'genericPin',
      title: 'Arrive ' + f.dest,
      subtitle: f.number + ' from ' + f.orig,
      tinyIcon: ICON,
      body: arrLines.join('\n') || ' '
    },
    actions: action
  };
  return cancelled ? [depPin] : [depPin, arrPin];
}

// What changed since the last push, for an update notification.
function changes(prev, f) {
  if (!prev) return null;
  var out = [];
  if (f.depGate && prev.depGate !== f.depGate) out.push('Gate ' + f.depGate);
  var dep = f.depEst || f.depSched;
  if (prev.dep && Math.abs(prev.dep - dep) >= 5 * 60) out.push('Departs ' + clock(dep));
  if (f.status === ST.CANCELLED && prev.status !== ST.CANCELLED) out.push('Cancelled');
  if (f.belt && prev.belt !== f.belt) out.push('Bags on belt ' + f.belt);
  return out.length ? out.join(', ') : null;
}

function load(key, def) {
  try { return JSON.parse(localStorage.getItem(key)) || def; } catch (e) { return def; }
}

// Push pins for every flight whose content changed. force pushes regardless.
function sync(flights, settings, force, cb) {
  var pushed = load('contrail-pins', {});
  var todo = [];
  flights.forEach(function (f) {
    var pins = buildPins(f, settings);
    var sig = String(hash(JSON.stringify(pins)));
    var prev = pushed[f.id];
    if (!force && prev && prev.sig === sig) return;
    var note = changes(prev, f);
    if (note) {
      pins[0].updateNotification = {
        time: iso(Date.now() / 1000),
        layout: { type: 'genericNotification', tinyIcon: ICON, title: f.number + ' update', body: note }
      };
    }
    todo.push({ f: f, pins: pins, sig: sig });
  });
  var errors = 0;
  (function next() {
    var item = todo.shift();
    if (!item) {
      localStorage.setItem('contrail-pins', JSON.stringify(pushed));
      return cb && cb(errors ? 'Some pins failed' : null);
    }
    var left = item.pins.length;
    item.pins.forEach(function (pin) {
      call('PUT', pin.id, pin, function (err) {
        if (err) { errors++; console.log('Contrail: ' + err); }
        if (--left === 0) {
          if (!errors) {
            pushed[item.f.id] = { sig: item.sig, depGate: item.f.depGate, belt: item.f.belt,
              dep: item.f.depEst || item.f.depSched, status: item.f.status };
          }
          next();
        }
      });
    });
  })();
}

function remove(id) {
  call('DELETE', 'contrail-' + id + '-dep');
  call('DELETE', 'contrail-' + id + '-arr');
  var pushed = load('contrail-pins', {});
  delete pushed[id];
  localStorage.setItem('contrail-pins', JSON.stringify(pushed));
}

module.exports = { sync: sync, remove: remove, hash: hash };
