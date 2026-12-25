// Reads the session-*.csv files of Live Monitor. No DOM: used by the worker and by the tests.

const HEADER = 'time_ms,signal,value,unit,source,quality';
/** Rows of one block that are this close in time make one sample. */
const BLOCK_MS = 400;
/** A small step back is jitter between writers. More than this is a restart of the clock. */
const BACK_MS = 1000;
const SOURCE_DEMO = '3';

const strip = (line) => (line.charCodeAt(line.length - 1) === 13 ? line.slice(0, -1) : line);

function* lines(text) {
  let from = text.charCodeAt(0) === 0xfeff ? 1 : 0;
  while (from < text.length) {
    let end = text.indexOf('\n', from);
    if (end < 0) end = text.length;
    yield strip(text.slice(from, end));
    from = end + 1;
  }
}

/** Order in which the car wrote the files: by session number, the rest by name after them. */
export function sortFiles(files) {
  const number = (f) => {
    const m = /session-(\d+)/i.exec(f.name);
    return m ? Number(m[1]) : Infinity;
  };
  return [...files].sort((a, b) => {
    const x = number(a), y = number(b);
    return x === y ? a.name.localeCompare(b.name, 'en', { numeric: true }) : x - y;
  });
}

export class LogParser {
  constructor() {
    this.trips = [];
    this.trip = null;
    this.files = [];
  }

  addFile(name, text) {
    const info = { name, rows: 0, bad: 0, ok: true };
    this.files.push(info);
    let first = true;
    for (const line of lines(text)) {
      if (first) {
        first = false;
        if (line.trim() !== HEADER) { info.ok = false; return info; }
        continue;
      }
      if (!line || line === HEADER) continue;
      if (this.#row(line, name)) info.rows++;
      else info.bad++;
    }
    if (first) info.ok = false;
    return info;
  }

  #row(line, file) {
    const f = line.split(',');
    if (f.length !== 6 || !/^\d+$/.test(f[0])) return false;
    const [ms, key, value, unit, source, quality] = f;
    const t = Number(ms);
    if (key === 'error') {
      this.#at(t, file).errors.push({ ms: t, reason: value, request: unit });
      return true;
    }
    if (!/^(\d+|[a-z][a-z0-9_]*)$/.test(key)) return false;
    let v = NaN;
    if (quality === '1') {
      v = value === '' ? NaN : Number(value);
      if (!Number.isFinite(v)) return false;
    }
    this.#value(this.#at(t, file), t, key, v, unit);
    if (source === SOURCE_DEMO) this.trip.demo = true;
    return true;
  }

  /** The trip that time t belongs to: a new one when the clock went back. */
  #at(t, file) {
    let trip = this.trip;
    if (!trip || t < trip.last - BACK_MS) {
      trip = { last: t, blocks: [], columns: new Map(), errors: [], files: [], demo: false };
      this.trip = trip;
      this.trips.push(trip);
    }
    if (t > trip.last) trip.last = t;
    if (trip.files[trip.files.length - 1] !== file) trip.files.push(file);
    return trip;
  }

  #value(trip, t, key, v, unit) {
    let column = trip.columns.get(key);
    if (!column) trip.columns.set(key, (column = { at: [], v: [], unit }));
    let block = trip.blocks.length - 1;
    const start = trip.blocks[block];
    const taken = column.at[column.at.length - 1] === block;
    if (block < 0 || (t > start && (taken || t - start > BLOCK_MS))) {
      trip.blocks.push(t);
      block++;
    } else if (taken) {
      column.v[column.v.length - 1] = v;
      return;
    }
    column.at.push(block);
    column.v.push(v);
  }

  finish() {
    return { trips: this.trips.map(buildTrip), files: this.files };
  }
}

function buildTrip(raw) {
  const n = raw.blocks.length;
  const starts = [raw.blocks[0], raw.errors[0]?.ms].filter((x) => x !== undefined);
  const startMs = Math.min(...starts);
  const times = Float64Array.from(raw.blocks, (ms) => (ms - startMs) / 1000);
  const series = {}, units = {};
  for (const [key, c] of raw.columns) {
    if (!c.v.some(Number.isFinite)) continue;
    const a = new Float64Array(n).fill(NaN);
    for (let i = 0; i < c.at.length; i++) a[c.at[i]] = c.v[i];
    series[key] = a;
    units[key] = c.unit;
  }
  const hasPosition = cleanPosition(series);
  return {
    startMs,
    duration: Math.max(0, (raw.last - startMs) / 1000),
    times, series, units, hasPosition,
    errors: raw.errors.map((e) => ({ t: Math.max(0, (e.ms - startMs) / 1000), reason: e.reason, request: e.request })),
    files: raw.files,
    demo: raw.demo,
  };
}

/** Keeps only complete and possible positions. 0,0 is what a receiver without a fix gives. */
function cleanPosition(series) {
  const { lat, lon } = series;
  let count = 0;
  if (lat && lon) {
    for (let i = 0; i < lat.length; i++) {
      const ok = Math.abs(lat[i]) <= 90 && Math.abs(lon[i]) <= 180 && !(lat[i] === 0 && lon[i] === 0);
      if (ok) count++;
      else lat[i] = lon[i] = NaN;
    }
  }
  if (!count) { delete series.lat; delete series.lon; }
  return count > 0;
}

export function parseLogs(files) {
  const p = new LogParser();
  for (const f of sortFiles(files)) p.addFile(f.name, f.text);
  return p.finish();
}

/**
 * Copy of the CSV without position. It keeps only complete rows of the signals known not to be a
 * position, so a damaged row or a future position field cannot pass.
 */
export function removePosition(texts) {
  const out = [HEADER];
  for (const text of texts) {
    for (const line of lines(text)) {
      if (/^\d+,(\d+|error|speed),[^,]*,[^,]*,\d+,\d+$/.test(line)) out.push(line);
    }
  }
  return out.join('\n') + '\n';
}

export function exportName(names) {
  const base = (n) => n.replace(/\.csv$/i, '');
  if (names.length === 1) return `${base(names[0])}-no-position.csv`;
  const last = /(\d+)\D*$/.exec(base(names[names.length - 1]));
  return `${base(names[0])}${last ? `-to-${last[1]}` : ''}-no-position.csv`;
}
