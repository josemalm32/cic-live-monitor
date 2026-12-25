// Calculations over a trip. No DOM. Times are seconds from the start of the trip.

/** Limits of this tool, not of BMW. The page shows them beside every result. */
export const LIMITS = {
  gap: 5,                 // s without samples: the line and the calculations are cut
  pull: { pedal: 80, dip: 50, rise: 800, seconds: 2, gap: 2.5 },
  accel: { seconds: 40, dip: 3, gap: 3 },
  rail: { percent: 15, bar: 30, seconds: 5, rpm: 500 },
  boost: { hPa: 200, request: 200, seconds: 4 },
  temps: { 1: 110, 2: 130, 9: 70, 12: 800, 13: 750 },
  tempSeconds: 3,
  correction: { mg: 3, seconds: 5 },
};
const STANDARD_BARO = 1013;

export function nearestIndex(times, t) {
  let lo = 0, hi = times.length - 1;
  if (hi < 0) return -1;
  while (lo < hi) {
    const mid = (lo + hi) >> 1;
    if (times[mid] < t) lo = mid + 1;
    else hi = mid;
  }
  return lo > 0 && t - times[lo - 1] <= times[lo] - t ? lo - 1 : lo;
}

export function stats(times, values, from = -Infinity, to = Infinity) {
  let min = Infinity, max = -Infinity, sum = 0, count = 0;
  for (let i = 0; i < times.length; i++) {
    const v = values[i];
    if (times[i] < from || times[i] > to || !Number.isFinite(v)) continue;
    if (v < min) min = v;
    if (v > max) max = v;
    sum += v;
    count++;
  }
  return count ? { min, max, mean: sum / count, count } : null;
}

/** Metres between two positions. */
export function distance(lat1, lon1, lat2, lon2) {
  const r = Math.PI / 180;
  const a = Math.sin(((lat2 - lat1) * r) / 2) ** 2
    + Math.cos(lat1 * r) * Math.cos(lat2 * r) * Math.sin(((lon2 - lon1) * r) / 2) ** 2;
  return 2 * 6371000 * Math.asin(Math.min(1, Math.sqrt(a)));
}

/** km/h from position, between the previous and the next fix. */
export function speedFromPosition(times, lat, lon) {
  const out = new Float64Array(times.length).fill(NaN);
  const at = [];
  for (let i = 0; i < times.length; i++) if (Number.isFinite(lat[i]) && Number.isFinite(lon[i])) at.push(i);
  for (let k = 0; k < at.length; k++) {
    const near = (j) => (j >= 0 && j < at.length && Math.abs(times[at[j]] - times[at[k]]) <= LIMITS.accel.gap ? at[j] : at[k]);
    const a = near(k - 1), b = near(k + 1);
    if (a === b) continue;
    const kmh = (distance(lat[a], lon[a], lat[b], lon[b]) / (times[b] - times[a])) * 3.6;
    if (kmh < 350) out[at[k]] = kmh;
  }
  return out;
}

/** Adds speed_gps when the log has position but no speed. Returns the key to use, or null. */
export function ensureSpeed(trip) {
  if (trip.series.speed) return 'speed';
  if (!trip.series.speed_gps && trip.hasPosition) {
    const v = speedFromPosition(trip.times, trip.series.lat, trip.series.lon);
    if (v.some(Number.isFinite)) trip.series.speed_gps = v;
  }
  return trip.series.speed_gps ? 'speed_gps' : null;
}

/** Metres driven, without the parts where there are no positions. */
export function routeLength(trip) {
  const { lat, lon } = trip.series;
  let sum = 0, last = -1;
  if (!lat) return 0;
  for (let i = 0; i < lat.length; i++) {
    if (!Number.isFinite(lat[i])) continue;
    if (last >= 0 && trip.times[i] - trip.times[last] <= LIMITS.gap) sum += distance(lat[last], lon[last], lat[i], lon[i]);
    last = i;
  }
  return sum;
}

/** Relative boost: the logged one, or manifold minus atmospheric. */
function boostSeries(trip) {
  const s = trip.series;
  if (s[32]) return s[32];
  if (s[3] && s[4]) return s[3].map((v, i) => (v - s[4][i]) / 1000);
  return null;
}

/** Stretches with the pedal down and rising RPM. */
export function findPulls(trip) {
  const L = LIMITS.pull, { times, series } = trip;
  const rpm = series[0], pedalKey = series[19] ? '19' : series[29] ? '29' : null;
  if (!rpm || !pedalKey) return { pedalKey, pulls: null };
  const pedal = series[pedalKey];
  const channels = { power: series[33] || null, torque: series[5] || null, boost: boostSeries(trip) };
  const pulls = [];
  let run = [];
  const close = () => {
    const a = run[0], b = run[run.length - 1];
    if (run.length >= 3 && times[b] - times[a] >= L.seconds && rpm[b] - rpm[a] >= L.rise) {
      const pull = { start: times[a], end: times[b], rpmFrom: rpm[a], rpmTo: rpm[b], index: run, peak: {}, points: {} };
      for (const [name, v] of Object.entries(channels)) {
        if (!v) continue;
        const pts = run.filter((i) => Number.isFinite(v[i])).map((i) => ({ rpm: rpm[i], value: v[i], t: times[i] }));
        if (!pts.length) continue;
        pull.peak[name] = pts.reduce((m, p) => (p.value > m.value ? p : m));
        pull.points[name] = pts.sort((x, y) => x.rpm - y.rpm);
      }
      pulls.push(pull);
    }
    run = [];
  };
  for (let i = 0; i < times.length; i++) {
    if (!Number.isFinite(rpm[i]) || !Number.isFinite(pedal[i])) continue;
    if (run.length) {
      const last = run[run.length - 1];
      if (pedal[i] < L.pedal || times[i] - times[last] > L.gap || rpm[i] < rpm[last] - L.dip) close();
    }
    if (pedal[i] >= L.pedal) run.push(i);
  }
  close();
  return { pedalKey, pulls };
}

/**
 * Times between two speeds, interpolated between samples. From standstill the start is between two
 * samples: it is taken from the acceleration of the first two moving samples.
 */
export function findAccelerations(times, speed, from, to, standstill = 3) {
  const L = LIMITS.accel, t = [], v = [], out = [];
  for (let i = 0; i < times.length; i++) if (Number.isFinite(speed[i])) { t.push(times[i]); v.push(speed[i]); }
  const low = from || standstill;
  const cross = (a, b, level) => t[a] + ((level - v[a]) / (v[b] - v[a])) * (t[b] - t[a]);
  for (let i = 1; i < t.length; i++) {
    if (!(v[i - 1] < to && v[i] >= to) || t[i] - t[i - 1] > L.gap) continue;
    const end = cross(i - 1, i, to);
    let min = v[i - 1], j = i - 1, ok = true;
    while (v[j] > low) {
      j--;
      if (j < 0 || t[j + 1] - t[j] > L.gap || end - t[j] > L.seconds + 1 || v[j] >= to || v[j] > min + L.dip) { ok = false; break; }
      if (v[j] < min) min = v[j];
    }
    if (!ok) continue;
    let start;
    if (from) start = cross(j, j + 1, from);
    else {
      const a = (v[j + 2] - v[j + 1]) / (t[j + 2] - t[j + 1]);
      start = a > 0 ? Math.max(t[j], t[j + 1] - v[j + 1] / a) : t[j];
    }
    if (end - start <= L.seconds && end > start) out.push({ start, end, seconds: end - start, error: Math.max(t[j + 1] - t[j], t[i] - t[i - 1]) });
  }
  return out;
}

/** Stretches where score >= 1 for at least `seconds`. NaN samples do not count for or against. */
export function sustained(times, score, seconds) {
  const out = [];
  let run = null;
  const close = () => { if (run && run.end - run.start >= seconds) out.push(run); run = null; };
  for (let i = 0; i < times.length; i++) {
    if (run && times[i] - run.end > LIMITS.gap) close();
    if (!Number.isFinite(score[i])) continue;
    if (score[i] < 1) { close(); continue; }
    if (!run) run = { start: times[i], end: times[i], peak: i };
    run.end = times[i];
    if (score[i] > score[run.peak]) run.peak = i;
  }
  close();
  return out;
}

export function findRegenerations(trip) {
  const { times, series } = trip, active = series[17], soot = series[15];
  const out = [];
  let run = null, before = -1;
  const close = (complete) => { if (run) out.push({ ...run, complete }); run = null; };
  for (let i = 0; i < times.length; i++) {
    if (!Number.isFinite(active[i])) continue;
    if (before >= 0 && times[i] - times[before] > 60) { close(false); before = -1; }
    if (active[i] >= 0.5) {
      if (!run) run = { start: times[i], end: times[i], fromStart: before < 0, sootStart: NaN, sootEnd: NaN, maxTemp: NaN };
      run.end = times[i];
      if (soot && Number.isFinite(soot[i])) {
        if (Number.isNaN(run.sootStart)) run.sootStart = soot[i];
        run.sootEnd = soot[i];
      }
      const temp = series[13]?.[i] ?? NaN;
      if (Number.isFinite(temp) && !(temp <= run.maxTemp)) run.maxTemp = temp;
    } else close(true);
    before = i;
  }
  close(false);
  return out;
}

export function groupErrors(errors) {
  const map = new Map();
  for (const e of errors) {
    const k = `${e.reason}\n${e.request}`;
    const g = map.get(k);
    if (g) { g.count++; g.last = e.t; } else map.set(k, { reason: e.reason, request: e.request, count: 1, first: e.t, last: e.t });
  }
  return [...map.values()].sort((a, b) => b.count - a.count);
}

/** `items: null` means the log lacks the signals, which is not the same as nothing found. */
export function buildReport(trip) {
  const { times, series: s } = trip, L = LIMITS, report = [];

  let items = null;
  if (s[7] && s[8]) {
    const limit = (i) => Math.max(L.rail.bar, (s[8][i] * L.rail.percent) / 100);
    const score = Float64Array.from(times, (_, i) => (s[0] && !(s[0][i] >= L.rail.rpm)) || !(s[8][i] > 0)
      ? NaN : Math.abs(s[7][i] - s[8][i]) / limit(i));
    items = sustained(times, score, L.rail.seconds).map((e) => ({ ...e, key: '7', value: s[7][e.peak], target: s[8][e.peak], limit: limit(e.peak) }));
  }
  report.push({ id: 'rail', items });

  items = null;
  if (s[3] && s[6]) {
    const score = Float64Array.from(times, (_, i) => {
      const baro = Number.isFinite(s[4]?.[i]) ? s[4][i] : STANDARD_BARO;
      if (!Number.isFinite(s[6][i])) return NaN;
      return s[6][i] < baro + L.boost.request ? 0 : Math.abs(s[3][i] - s[6][i]) / L.boost.hPa;
    });
    items = sustained(times, score, L.boost.seconds).map((e) => ({ ...e, key: '3', value: s[3][e.peak], target: s[6][e.peak], limit: L.boost.hPa }));
  }
  report.push({ id: 'boost', items });

  items = null;
  for (const [key, limit] of Object.entries(L.temps)) {
    if (!s[key]) continue;
    const found = sustained(times, s[key].map((v) => v / limit), L.tempSeconds);
    items = (items || []).concat(found.map((e) => ({ ...e, key, value: s[key][e.peak], limit })));
  }
  report.push({ id: 'temps', items, checked: Object.keys(L.temps).filter((k) => s[k]) });

  items = null;
  for (let k = 20; k <= 25; k++) {
    if (!s[k]) continue;
    const found = sustained(times, s[k].map((v) => Math.abs(v) / L.correction.mg), L.correction.seconds);
    items = (items || []).concat(found.map((e) => ({ ...e, key: String(k), value: s[k][e.peak], limit: L.correction.mg })));
  }
  report.push({ id: 'corrections', items });

  report.push({ id: 'regens', items: s[17] ? findRegenerations(trip) : null });
  report.push({ id: 'errors', items: groupErrors(trip.errors) });
  for (const r of report) if (r.items && r.id !== 'errors') r.items.sort((a, b) => a.start - b.start);
  return report;
}

/** Rounded limits of equal steps between the 2nd and 98th percentile, so one spike does not flatten the map. */
export function colorSteps(values, count) {
  const v = Array.from(values).filter(Number.isFinite).sort((a, b) => a - b);
  if (!v.length) return null;
  const lo = v[Math.floor((v.length - 1) * 0.02)], hi = v[Math.ceil((v.length - 1) * 0.98)];
  if (hi <= lo) return { lo, hi: lo, edges: [] };
  return { lo, hi, edges: Array.from({ length: count - 1 }, (_, i) => lo + ((hi - lo) * (i + 1)) / count) };
}

export function stepOf(steps, v) {
  let k = 0;
  while (k < steps.edges.length && v >= steps.edges[k]) k++;
  return k;
}

/** Inserts an empty sample in long gaps, so that a chart does not draw a line across them. */
export function withGaps(times, columns) {
  const x = [], ys = columns.map(() => []);
  for (let i = 0; i < times.length; i++) {
    if (i && times[i] - times[i - 1] > LIMITS.gap) {
      x.push((times[i] + times[i - 1]) / 2);
      for (const y of ys) y.push(null);
    }
    x.push(times[i]);
    columns.forEach((c, k) => ys[k].push(Number.isFinite(c[i]) ? c[i] : null));
  }
  return [x, ...ys];
}
