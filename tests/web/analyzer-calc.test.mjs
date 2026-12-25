import test from 'node:test';
import assert from 'node:assert/strict';
import * as C from '../../web/analyzer/calc.js';
import { signalInfo, tripGroups, SIGNALS, GROUPS } from '../../web/analyzer/signals.js';
import { TEXT } from '../../web/analyzer/i18n.js';

const range = (n, f = (i) => i) => Float64Array.from({ length: n }, (_, i) => f(i));
const trip = (n, series, errors = []) => ({
  times: range(n), errors, hasPosition: !!series.lat,
  series: Object.fromEntries(Object.entries(series).map(([k, f]) => [k, typeof f === 'function' ? range(n, f) : range(n, () => f)])),
});
const near = (a, b, tolerance) => assert.ok(Math.abs(a - b) <= tolerance, `${a} is not ${b} ± ${tolerance}`);
const check = (t, id) => C.buildReport(t).find((r) => r.id === id).items;

test('nearest sample and statistics of a range', () => {
  const t = range(5);
  assert.equal(C.nearestIndex(t, 2.4), 2);
  assert.equal(C.nearestIndex(t, 2.6), 3);
  assert.equal(C.nearestIndex(t, -9), 0);
  assert.equal(C.nearestIndex(t, 99), 4);
  assert.equal(C.nearestIndex([], 1), -1);
  assert.deepEqual(C.stats(t, [1, NaN, 3, 8, 100], 0, 3), { min: 1, max: 8, mean: 4, count: 3 });
  assert.equal(C.stats(t, [NaN, NaN, NaN, NaN, NaN]), null);
});

test('speed and length from position', () => {
  near(C.distance(0, 0, 0, 1), 111195, 1);
  const step = 20 / 111194.93; // 20 m each second = 72 km/h
  const t = trip(10, { lat: (i) => i * step, lon: 0.5 });
  assert.equal(C.ensureSpeed(t), 'speed_gps');
  for (const v of t.series.speed_gps) near(v, 72, 0.01);
  near(C.routeLength(t), 180, 0.01);
  t.series.speed = range(10, () => 70);
  assert.equal(C.ensureSpeed(t), 'speed');
  assert.equal(C.ensureSpeed(trip(3, { 0: 800 })), null);
});

test('0-100 from standstill, sampled at 1 Hz between the real instants', () => {
  // Leaves at 5.4 s with 12.5 km/h per second: 8 s to 100.
  const speed = range(30, (i) => Math.max(0, i - 5.4) * 12.5);
  const [run, ...rest] = C.findAccelerations(range(30), speed, 0, 100);
  assert.equal(rest.length, 0);
  near(run.start, 5.4, 0.01);
  near(run.seconds, 8, 0.01);
  assert.equal(run.error, 1);
});

test('80-120: crossing, small dips, and what is not a run', () => {
  const t = range(30), find = (f) => C.findAccelerations(t, range(30, f), 80, 120);
  near(find((i) => 60 + i * 5)[0].seconds, 8, 0.01);
  near(find((i) => 60 + i * 5 - (i === 9 ? 6 : 0))[0].seconds, 8, 0.01);
  assert.equal(find((i) => 90 + i * 5).length, 0);                       // never at 80
  assert.equal(find((i) => (i < 8 ? 70 + i * 5 : i < 14 ? 90 : 90 + (i - 14) * 5)).length, 0); // lifted in the middle
  assert.equal(find((i) => (i < 12 ? 60 + i * 5 : i % 2 ? 121 : 119)).length, 1); // hovering at 120 counts once
  const gap = Float64Array.from(t, (i) => (i > 6 ? i + 60 : i));
  assert.equal(C.findAccelerations(gap, range(30, (i) => 60 + i * 5), 80, 120).length, 0);
});

test('pulls: pedal down and rising RPM, cut at a gear change', () => {
  const rpm = (i) => (i < 5 ? 1500 : i < 12 ? 1500 + (i - 4) * 400 : i < 20 ? 2500 + (i - 12) * 300 : 4000);
  const t = trip(30, { 0: rpm, 19: (i) => (i >= 5 && i < 20 ? 100 : 10), 33: (i) => rpm(i) / 20, 5: 400, 3: 2400, 4: 1000 });
  const { pulls, pedalKey } = C.findPulls(t);
  assert.equal(pedalKey, '19');
  assert.deepEqual(pulls.map((p) => [p.start, p.end, p.rpmFrom, p.rpmTo]), [[5, 11, 1900, 4300], [12, 19, 2500, 4600]]);
  assert.deepEqual(pulls[0].peak.power, { rpm: 4300, value: 215, t: 11 });
  near(pulls[0].peak.boost.value, 1.4, 1e-9);
  assert.deepEqual(C.findPulls(trip(9, { 0: 900 })), { pedalKey: null, pulls: null });
  assert.deepEqual(C.findPulls(trip(9, { 0: 900, 19: 100 })).pulls, []);
});

test('sustained: duration, peak, empty samples and gaps', () => {
  const t = range(12);
  const s = [0, 1, 2, NaN, 1, 0, 1, 1, 0, 0, 0, 0];
  assert.deepEqual(C.sustained(t, s, 3), [{ start: 1, end: 4, peak: 2 }]);
  assert.deepEqual(C.sustained([0, 1, 60, 61], [1, 1, 1, 1], 3), []);
});

test('report: rail', () => {
  const t = trip(30, { 0: 2000, 7: (i) => (i >= 10 && i <= 16 ? 700 : 1000), 8: 1000 });
  assert.deepEqual(check(t, 'rail'), [{ start: 10, end: 16, peak: 10, key: '7', value: 700, target: 1000, limit: 150 }]);
  assert.deepEqual(check(trip(30, { 0: 0, 7: 0, 8: 300 }), 'rail'), []);   // engine stopped
  assert.deepEqual(check(trip(30, { 7: (i) => (i % 4 ? 1000 : 500), 8: 1000 }), 'rail'), []); // not sustained
  assert.equal(check(trip(30, { 7: 1000 }), 'rail'), null);
});

test('report: boost only while the engine asks for it', () => {
  assert.equal(check(trip(20, { 3: 1500, 4: 1000, 6: 2000 }), 'boost').length, 1);
  assert.equal(check(trip(20, { 3: 400, 4: 1000, 6: 1100 }), 'boost').length, 0);
  assert.equal(check(trip(20, { 3: 1500, 4: 1000 }), 'boost'), null);
});

test('report: temperatures, corrections, regenerations and errors', () => {
  const t = trip(40, {
    1: (i) => (i >= 5 && i < 10 ? 112 : 90), 22: (i) => (i > 20 ? -3.5 : 0),
    17: (i) => (i < 3 || (i >= 10 && i <= 20) ? 1 : 0), 15: (i) => 30 - i, 13: 610,
  }, [{ t: 1, reason: 'no reply', request: 'A' }, { t: 2, reason: 'NRC 31', request: 'B' }, { t: 9, reason: 'no reply', request: 'A' }]);
  const temps = check(t, 'temps');
  assert.deepEqual([temps.length, temps[0].key, temps[0].value, temps[0].limit], [1, '1', 112, 110]);
  assert.equal(check(t, 'corrections')[0].value, -3.5);
  const regens = check(t, 'regens');
  assert.deepEqual(regens.map((r) => [r.start, r.end, r.fromStart, r.complete]), [[0, 2, true, true], [10, 20, false, true]]);
  assert.deepEqual([regens[1].sootStart, regens[1].sootEnd, regens[1].maxTemp], [20, 10, 610]);
  assert.deepEqual(check(t, 'errors')[0], { reason: 'no reply', request: 'A', count: 2, first: 1, last: 9 });
});

test('colour steps ignore spikes', () => {
  const s = C.colorSteps([...range(100), 1e6], 5);
  assert.ok(s.hi < 100);
  assert.equal(C.stepOf(s, -5), 0);
  assert.equal(C.stepOf(s, 1e6), 4);
  assert.equal(C.stepOf(C.colorSteps([3, 3, 3], 5), 3), 0);
  assert.equal(C.colorSteps([NaN], 5), null);
});

test('long gaps cut the line', () => {
  assert.deepEqual(C.withGaps([0, 1, 60], [[1, NaN, 3]]), [[0, 1, 30.5, 60], [1, null, null, 3]]);
});

test('signals: groups share a unit, position has no chart, both languages complete', () => {
  for (const g of GROUPS) assert.equal(new Set(g.keys.map((k) => SIGNALS[k].unit)).size, 1, g.id);
  const t = trip(2, { 8: 1, lat: 1, lon: 1, 40: 1 });
  assert.deepEqual(tripGroups(t).map((g) => g.keys), [['8'], ['40']]);
  assert.equal(signalInfo('40', 'es', { 40: 'V' }).unit, 'V');
  assert.deepEqual(Object.keys(TEXT.es).sort(), Object.keys(TEXT.en).sort());
});
