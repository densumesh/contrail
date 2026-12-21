// Run with: npm test
var test = require('node:test');
var assert = require('node:assert');
var ics = require('../src/pkjs/ics.js');

function trip(text) {
  var evs = ics.parseEvents(text);
  assert.strictEqual(evs.length, 1);
  return ics.eventToTrip(evs[0]);
}

// Shaped like a real Flighty Calendar Export event (Dec 2026): zero-width spaces
// around the arrow, "✈" prefix, "•" separator, arrival time in the departure zone.
var FLIGHTY = [
  'BEGIN:VCALENDAR',
  'BEGIN:VEVENT',
  'DESCRIPTION:Alaska 12\\nSeattle to New York\\n↗ 7:05 AM PST\\n↘ 3:30 PM EST\\nFli',
  ' ght time 5 hr\\, 25 min\\n\\nOpen in Flighty flighty://flight/00000000-0000-0000-0000-000000000000',
  'DTEND;TZID=America/Los_Angeles:20270110T123000',
  'DTSTART;TZID=America/Los_Angeles:20270110T070500',
  'LOCATION:Seattle-Tacoma International',
  'SUMMARY:✈ SEA\u200B→\u200BJFK • AS 12',
  'UID:TEST-1',
  'END:VEVENT',
  'END:VCALENDAR',
  ''
].join('\r\n');

test('Flighty title with zero-width spaces around the arrow', function () {
  var t = trip(FLIGHTY);
  assert.strictEqual(t.number, 'AS 12');
  assert.strictEqual(t.orig, 'SEA');
  assert.strictEqual(t.dest, 'JFK');
  assert.strictEqual(t.seat, '');
  assert.strictEqual(new Date(t.depSched * 1000).toISOString(), '2027-01-10T15:05:00.000Z');
  assert.strictEqual(new Date(t.arrSched * 1000).toISOString(), '2027-01-10T20:30:00.000Z');
});

test('plain route and seat in the description', function () {
  var t = trip([
    'BEGIN:VEVENT',
    'DTSTART:20270201T180000Z',
    'DTEND:20270201T210000Z',
    'SUMMARY:UA 1234 SFO -> JFK',
    'DESCRIPTION:Seat: 14C',
    'END:VEVENT'
  ].join('\n'));
  assert.strictEqual(t.number, 'UA 1234');
  assert.strictEqual(t.orig + t.dest, 'SFOJFK');
  assert.strictEqual(t.seat, '14C');
});

test('non-flight events are skipped', function () {
  var t = trip('BEGIN:VEVENT\nDTSTART:20270201T180000Z\nSUMMARY:Dentist\nEND:VEVENT');
  assert.strictEqual(t, null);
});
