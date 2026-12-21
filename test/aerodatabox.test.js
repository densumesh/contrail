// Run with: npm test
var test = require('node:test');
var assert = require('node:assert');

var store = {};
global.localStorage = {
  getItem: function (k) { return k in store ? store[k] : null; },
  setItem: function (k, v) { store[k] = String(v); }
};
var adb = require('../src/pkjs/aerodatabox.js');

// Shaped like AeroDataBox timetable records ("Basic" quality, no live status).
function leg(o, d, local, utc) {
  return {
    departure: { airport: { iata: o }, scheduledTime: { local: local, utc: utc }, terminal: '3' },
    arrival: {
      airport: { iata: d, municipalityName: d + ' City', location: { lat: 1.5, lon: -2.5 } },
      scheduledTime: { utc: '2027-01-04 03:42Z' }, terminal: '2'
    },
    aircraft: { model: 'Boeing 737-800' },
    greatCircleDistance: { mile: 651.2, km: 1048 }
  };
}
var trip = { number: 'XX 1', orig: 'AAA', depSched: Date.parse('2027-01-04T01:26:00Z') / 1000 };

test('picks the leg from the trip origin', function () {
  var list = [leg('BBB', 'CCC', '2027-01-03 23:00-08:00', '2027-01-04 07:00Z'),
              leg('AAA', 'BBB', '2027-01-03 18:26-07:00', '2027-01-04 01:26Z')];
  assert.strictEqual(adb.pick(list, trip).departure.airport.iata, 'AAA');
});

test('timetable data is marked schedule-only and carries the destination', function () {
  var x = adb.extract(leg('AAA', 'BBB', '2027-01-03 18:26-07:00', '2027-01-04 01:26Z'), 'mi');
  assert.strictEqual(x.scheduleOnly, true);
  assert.strictEqual(x.status, undefined);
  assert.strictEqual(x.aircraft, '737-800');
  assert.strictEqual(x.distance, '651 mi');
  assert.strictEqual(x.depTerm + x.arrTerm, '32');
  assert.strictEqual(x.destLat, 1.5);
  assert.strictEqual(x.depSched, trip.depSched);
});

test('stops at the monthly unit cap', function (t, done) {
  var d = new Date();
  store['contrail-adb-usage'] = JSON.stringify({ month: d.getUTCFullYear() + '-' + (d.getUTCMonth() + 1), spent: adb.CAP });
  adb.lookup('key', { number: 'XX 1', depSched: trip.depSched, feedDate: '2027-01-03' }, 'mi', function (err) {
    assert.strictEqual(err, 'quota');
    done();
  });
});
