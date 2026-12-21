// Sample flights relative to now, for trying the app without a calendar.
var ST = require('./aerodatabox').ST;

module.exports = function () {
  var now = Math.floor(Date.now() / 1000);
  var min = 60, hr = 3600, day = 86400;
  return [
    {
      id: 'DEMO-AS1197', number: 'AS 1197', orig: 'LAX', dest: 'SEA',
      depSched: now - hr - 5 * min, depEst: now - hr, arrSched: now + hr + 20 * min, arrEst: now + hr + 25 * min,
      depTerm: '6', depGate: '64B', arrTerm: '', arrGate: 'N12', belt: '14',
      status: ST.DEPARTED, aircraft: '737-900', reg: 'N492AS', seat: '8A', distance: '954 mi', live: true,
      city: 'Seattle', destLat: 47.449, destLon: -122.309, wx: { temp: 44, icon: 5, day: true }
    },
    {
      id: 'DEMO-UA1234', number: 'UA 1234', orig: 'SFO', dest: 'JFK',
      depSched: now + 3 * hr, depEst: now + 3 * hr + 20 * min,
      arrSched: now + 8 * hr + 35 * min, arrEst: now + 8 * hr + 42 * min,
      depTerm: '3', depGate: 'B12', arrTerm: '7', arrGate: 'C7', belt: '6',
      status: ST.DELAYED, aircraft: '737 MAX 9', reg: 'N37502', seat: '14C', distance: '2,572 mi', live: true,
      city: 'New York', destLat: 40.641, destLon: -73.778, wx: { temp: 31, icon: 2, day: false }
    },
    {
      id: 'DEMO-BA112', number: 'BA 112', orig: 'JFK', dest: 'LHR',
      depSched: now + 7 * day, depEst: 0, arrSched: now + 7 * day + 7 * hr, arrEst: 0,
      depTerm: '8', depGate: '', arrTerm: '5', arrGate: '', belt: '',
      status: ST.UNKNOWN, aircraft: '777-300ER', reg: '', seat: '31K', distance: '3,451 mi', live: false,
      city: 'London', destLat: 51.470, destLon: -0.454, wx: { temp: 47, icon: 3, day: true }
    }
  ];
};
