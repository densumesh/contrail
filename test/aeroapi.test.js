// Run with: npm test
var test = require('node:test');
var assert = require('node:assert');

var store = {};
global.localStorage = {
  getItem: function (k) { return k in store ? store[k] : null; },
  setItem: function (k, v) { store[k] = String(v); }
};
var aeroapi = require('../src/pkjs/aeroapi.js');
var ST = aeroapi.ST;

// Shaped like real AeroAPI /flights/{ident} records (Dec 2026). One flight
// number flies two legs a day, so the origin has to pick the right one.
function leg(o, d, out, extra) {
  var f = {
    ident_iata: 'XX123', cancelled: false, diverted: false,
    origin: { code: 'K' + o, code_iata: o, city: o + ' City' },
    destination: { code: 'K' + d, code_iata: d, city: d + ' City' },
    scheduled_out: out, estimated_out: out, scheduled_in: '2026-12-22T05:00:00Z',
    departure_delay: 0, aircraft_type: 'B38M', registration: 'N12345',
    route_distance: 1234, gate_origin: 'E3', terminal_origin: '3', baggage_claim: '5'
  };
  for (var k in extra || {}) f[k] = extra[k];
  return f;
}

var trip = { number: 'XX 123', orig: 'AAA', depSched: Date.parse('2026-12-22T01:30:00Z') / 1000 };

test('picks the leg that leaves from the trip origin', function () {
  var list = [leg('BBB', 'CCC', '2026-12-22T01:30:00Z'), leg('AAA', 'BBB', '2026-12-22T01:26:00Z')];
  assert.strictEqual(aeroapi.pick(list, trip).origin.code_iata, 'AAA');
});

test('ignores a same-number flight on another day', function () {
  assert.strictEqual(aeroapi.pick([leg('AAA', 'BBB', '2026-12-23T01:26:00Z')], trip), null);
});

test('extracts what the watch shows', function () {
  var x = aeroapi.extract(leg('AAA', 'BBB', '2026-12-22T01:26:00Z'), 'km');
  assert.strictEqual(x.number, 'XX 123');
  assert.strictEqual(x.orig + x.dest, 'AAABBB');
  assert.strictEqual(x.depGate + '/' + x.depTerm + '/' + x.belt, 'E3/3/5');
  assert.strictEqual(x.aircraft, '737 MAX 8');
  assert.strictEqual(x.distance, '1,986 km');
  assert.strictEqual(x.city, 'BBB City');
  assert.strictEqual(x.status, ST.SCHEDULED);
});

test('status follows the flight through its day', function () {
  var out = '2026-12-22T01:26:00Z';
  function st(extra) { return aeroapi.extract(leg('AAA', 'BBB', out, extra), 'mi').status; }
  assert.strictEqual(st({ departure_delay: 1320 }), ST.DELAYED);
  assert.strictEqual(st({ departure_delay: 300 }), ST.SCHEDULED);
  assert.strictEqual(st({ actual_out: out }), ST.DEPARTED);
  assert.strictEqual(st({ actual_out: out, actual_in: '2026-12-22T04:00:00Z' }), ST.LANDED);
  assert.strictEqual(st({ cancelled: true }), ST.CANCELLED);
  assert.strictEqual(st({ diverted: true }), ST.DIVERTED);
});

test('unknown aircraft types show their code', function () {
  assert.strictEqual(aeroapi.extract(leg('AAA', 'BBB', '2026-12-22T01:26:00Z', { aircraft_type: 'C25B' }), 'mi').aircraft, 'C25B');
});

test('flights more than 2 days out are not looked up (and cost nothing)', function (t, done) {
  var far = { number: 'XX 123', depSched: Date.now() / 1000 + 5 * 86400 };
  aeroapi.lookup('key', far, 'mi', function (err, live) {
    assert.strictEqual(err, null);
    assert.strictEqual(live, null);
    assert.strictEqual(aeroapi.usage().spent, 0);
    done();
  });
});

test('stops at the monthly cap', function (t, done) {
  var d = new Date();
  store['contrail-aeroapi-usage'] = JSON.stringify({ month: d.getUTCFullYear() + '-' + (d.getUTCMonth() + 1), spent: aeroapi.CAP });
  var soon = { number: 'XX 123', depSched: Date.now() / 1000 + 3600 };
  aeroapi.lookup('key', soon, 'mi', function (err) {
    assert.strictEqual(err, 'quota');
    done();
  });
});
