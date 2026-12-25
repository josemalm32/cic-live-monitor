import { $, el, table, css, COLORS } from './dom.js';
import { t, lang, startLanguage, setLanguage, number, clock } from './i18n.js';
import { tripGroups, signalInfo } from './signals.js';
import { LIMITS, buildReport, ensureSpeed, findAccelerations, findPulls, nearestIndex, routeLength } from './calc.js';
import { exportName, sortFiles } from './parser.js';
import { ChartStack, rpmChart } from './charts.js';

const MAX_ROWS = 20;
const MAX_PULLS = COLORS.length;

const state = { files: [], result: null, trip: null, groups: [], hidden: new Set(), shown: new Set(), mapKey: null, pulls: new Map() };
let map = null, pullCharts = [];

// ---- Worker ----
const worker = new Worker(new URL('./worker.js', import.meta.url), { type: 'module' });
const waiting = new Map();
let calls = 0;
worker.onmessage = ({ data }) => {
  const w = waiting.get(data.id);
  waiting.delete(data.id);
  if (data.error) w.reject(new Error(data.error));
  else w.resolve(data.result);
};
worker.onerror = (e) => { for (const w of waiting.values()) w.reject(new Error(e.message || 'worker')); waiting.clear(); };
const ask = (type, files) => new Promise((resolve, reject) => {
  waiting.set(++calls, { resolve, reject });
  worker.postMessage({ id: calls, type, files });
});

// ---- Files ----
let lastOpen = 0;
async function open(files) {
  const known = new Set(state.files.map((f) => `${f.name}/${f.size}`));
  const all = state.files.concat([...files].filter((f) => !known.has(`${f.name}/${f.size}`)));
  if (!all.length) return;
  const mine = ++lastOpen;
  state.files = all; // so that files added while these are being read join them
  $('messages').replaceChildren(el('p', {}, t('reading')));
  try {
    const result = await ask('parse', all);
    if (mine !== lastOpen) return;
    state.files = all.filter((f) => result.files.some((r) => r.ok && r.name === f.name));
    state.result = result;
    state.trip = null;
    showResult();
  } catch (e) {
    if (mine === lastOpen) $('messages').replaceChildren(el('p', {}, `${t('failed')} ${e.message}`));
  }
}

function closeAll() {
  lastOpen++;
  Object.assign(state, { files: [], result: null, trip: null });
  showResult();
}

async function download() {
  try {
    const blob = await ask('strip', state.files);
    const a = el('a', { href: URL.createObjectURL(blob), download: exportName(sortFiles(state.files).map((f) => f.name)) });
    a.click();
    setTimeout(() => URL.revokeObjectURL(a.href), 10000);
  } catch (e) {
    $('messages').append(el('p', {}, `${t('failed')} ${e.message}`));
  }
}

// ---- Page ----
function showResult() {
  const { result } = state, trips = result?.trips || [];
  const notes = [];
  for (const f of result?.files || []) {
    if (!f.ok) notes.push(`${f.name}: ${t('badHeader')}.`);
    else if (f.bad) notes.push(`${f.name}: ${number(f.bad)} ${t('badRows')}.`);
  }
  if (result && !trips.length) notes.push(t('noTrips'));
  $('messages').replaceChildren(...notes.map((n) => el('p', {}, n)));
  $('open-label').textContent = t(state.files.length ? 'add' : 'open');
  $('strip').hidden = !trips.some((x) => x.hasPosition);
  $('strip').title = t('stripHint');
  $('clear').hidden = !result;
  $('results').hidden = !trips.length;
  if (!trips.length) { charts.reset(); return; }
  $('trip').replaceChildren(...trips.map((x, i) => el('option', { value: i }, `${i + 1} · ${clock(x.duration)} · ${x.files[0]}`)));
  $('trip-pick').hidden = trips.length < 2;
  // Starts with the longest trip: a short stop often leaves small ones around it.
  const best = trips.reduce((m, x, i) => (x.duration > trips[m].duration ? i : m), 0);
  const current = trips.indexOf(state.trip);
  $('trip').value = current >= 0 ? current : best;
  showTrip(trips[$('trip').value]);
}

function showTrip(trip) {
  if (trip !== state.trip) { charts.reset(); state.pulls.clear(); }
  state.trip = trip;
  state.speedKey = ensureSpeed(trip);
  state.groups = tripGroups(trip);
  const info = [clock(trip.duration), `${number(trip.times.length)} ${t('samples')}`, `${trip.files.length} ${t(trip.files.length === 1 ? 'file' : 'files')}`];
  if (trip.hasPosition) info.push(`${t('distance')} ${number(routeLength(trip) / 1000, 1)} km`);
  $('trip-info').textContent = info.join(' · ');
  $('demo').hidden = !trip.demo;
  showSignals();
  showCharts();
  showMap();
  showPulls();
  showReport();
}

const isOn = (g) => state.shown.has(g.id) || (g.on && !state.hidden.has(g.id));

function showSignals() {
  $('signal-list').replaceChildren(...state.groups.map((g) => {
    const box = el('input', { type: 'checkbox', checked: isOn(g) });
    box.onchange = () => {
      state.shown.delete(g.id);
      state.hidden.delete(g.id);
      (box.checked ? state.shown : state.hidden).add(g.id);
      showCharts();
    };
    return el('label', {}, box, g.keys.length > 3 ? `${signalInfo(g.keys[0], lang, state.trip.units).name} – ${signalInfo(g.keys.at(-1), lang).name.match(/\d+$/)?.[0] ?? ''}`
      : g.keys.map((k) => signalInfo(k, lang, state.trip.units).name).join(', '));
  }));
}

function showCharts() {
  if (!state.trip.times.length) { $('charts').replaceChildren(el('p', {}, t('noValues'))); return; }
  let groups = state.groups.filter(isOn);
  // A log with none of the usual signals still opens with something to look at.
  if (!groups.length && !state.hidden.size && !state.shown.size) groups = state.groups.slice(0, 4);
  charts.show(state.trip, groups);
}

const charts = new ChartStack($('charts'), (time) => map?.trip === state.trip && map.setCursor(time, nearestIndex(state.trip.times, time)));

let mapModule = null;
async function showMap() {
  const { trip } = state;
  $('map-section').hidden = !trip.hasPosition;
  $('workspace').classList.toggle('with-map', trip.hasPosition);
  if (!trip.hasPosition) return;
  const keys = state.groups.flatMap((g) => g.keys);
  if (!keys.includes(state.mapKey)) state.mapKey = state.speedKey || keys[0];
  $('map-signal').replaceChildren(...keys.map((k) => el('option', { value: k }, signalInfo(k, lang, trip.units).name)));
  $('map-signal').value = state.mapKey;
  mapModule ||= import('./map.js');
  const { RouteMap } = await mapModule;
  if (trip !== state.trip) return;
  map ||= new RouteMap($('map'), $('map-legend'), (time, click) => {
    charts.setCursor(time, click);
    map.setCursor(time, nearestIndex(state.trip.times, time));
  });
  if (map.trip !== trip) map.setTrip(trip);
  map.colorBy(state.mapKey);
}

function goTo(start, end) {
  const margin = Math.max(5, (end - start) * 0.5);
  charts.setRange(start - margin, end + margin);
  $('charts-section').scrollIntoView({ behavior: matchMedia('(prefers-reduced-motion: reduce)').matches ? 'auto' : 'smooth' });
}
const goButton = (start, end) => el('button', { type: 'button', class: 'link', title: t('goTo'), onclick: () => goTo(start, end) }, clock(start));

// ---- Pulls ----
const CHANNELS = [['power', 'kW', 0], ['torque', 'Nm', 0], ['boost', 'bar', 2]];

function showPulls() {
  const { trip } = state, { pulls, pedalKey } = findPulls(trip), out = [];
  pullCharts.forEach((stop) => stop());
  pullCharts = [];
  const drawings = [];
  if (!pulls) out.push(el('p', { class: 'note' }, t('pullsNoData')));
  else {
    out.push(el('p', { class: 'note' }, t('pullsNote', LIMITS.pull), pedalKey === '29' ? ` ${t('pullsThrottle')}` : ''));
    if (!pulls.length) out.push(el('p', {}, t('noPulls')));
    else {
      if (!state.pulls.size) {
        const best = [...pulls.keys()].sort((a, b) => (pulls[b].rpmTo - pulls[b].rpmFrom) - (pulls[a].rpmTo - pulls[a].rpmFrom)).slice(0, 3);
        best.sort((a, b) => a - b).forEach((n, slot) => state.pulls.set(n, slot));
      }
      const used = CHANNELS.filter(([c]) => pulls.some((p) => p.peak[c]));
      const peak = (p, c, unit, digits) => (p.peak[c] ? `${number(p.peak[c].value, digits)} ${unit} ${t('at')} ${number(p.peak[c].rpm)}` : '–');
      out.push(table([t('show'), t('start'), t('duration'), t('rpmRange'), ...used.map(([c]) => t(c))], pulls.map((p, n) => {
        const slot = state.pulls.get(n);
        const box = el('input', { type: 'checkbox', checked: slot !== undefined, disabled: slot === undefined && state.pulls.size >= MAX_PULLS });
        box.onchange = () => {
          if (box.checked) {
            const taken = new Set(state.pulls.values());
            let free = 0;
            while (taken.has(free)) free++;
            state.pulls.set(n, free);
          } else if (state.pulls.size > 1) state.pulls.delete(n);
          const top = $('pulls').querySelector('.scroll').scrollTop;
          showPulls();
          $('pulls').querySelector('.scroll').scrollTop = top;
          $('pulls').querySelectorAll('input')[n].focus({ preventScroll: true });
        };
        return [el('label', {}, box, ` ${n + 1} `, slot === undefined ? null : el('span', { class: 'key', color: css(COLORS[slot]) })),
          goButton(p.start, p.end), `${number(p.end - p.start, 1)} s`, `${number(p.rpmFrom)} – ${number(p.rpmTo)}`,
          ...used.map(([c, unit, digits]) => peak(p, c, unit, digits))];
      })));
      const grid = el('div', { class: 'pull-charts' });
      for (const [c, unit, digits] of used) {
        const lines = [...state.pulls].filter(([n]) => pulls[n].points[c]).sort((a, b) => a[0] - b[0])
          .map(([n, slot]) => ({ name: `${t('pull')} ${n + 1}`, color: css(COLORS[slot]), points: pulls[n].points[c] }));
        if (!lines.length) continue;
        const box = el('div');
        grid.append(el('div', {}, el('h3', {}, `${t(c)} (${unit}) / RPM`), box, el('p', { class: 'note' }, '\u00a0')));
        drawings.push(() => pullCharts.push(rpmChart(box, lines, digits)));
      }
      out.push(grid);
    }
  }
  out.push(...accelerations());
  $('pulls').replaceChildren(...out);
  drawings.forEach((draw) => draw());
}

function accelerations() {
  const { trip, speedKey } = state, out = [el('h3', {}, t('accel'))];
  if (!speedKey) return [...out, el('p', { class: 'note' }, t('accelNoData'))];
  const derived = speedKey === 'speed_gps';
  out.push(el('p', { class: 'note' }, t('accelNote'), derived ? ` ${t('accelGps')}` : ''));
  const rows = [];
  for (const [from, to] of [[0, 100], [80, 120]]) {
    const runs = findAccelerations(trip.times, trip.series[speedKey], from, to, derived ? 5 : 3).sort((a, b) => a.seconds - b.seconds);
    if (!runs.length) rows.push([`${from}–${to} km/h`, t('accelNone'), '', '']);
    for (const r of runs.slice(0, 5)) rows.push([`${from}–${to} km/h`, `≈ ${number(r.seconds, 1)} s`, `± ${number(r.error, 1)} s`, goButton(r.start, r.end)]);
  }
  out.push(table(['', t('duration'), t('margin'), t('start')], rows));
  return out;
}

// ---- Report ----
function showReport() {
  const { trip } = state, units = trip.units;
  const withUnit = (key, v) => { const i = signalInfo(key, lang, units); return `${number(v, i.digits)} ${i.unit}`.trim(); };
  const span = (e) => `${number(e.end - e.start)} s`;
  const name = (key) => signalInfo(key, lang, units).name;
  const temps = (r) => ({ seconds: LIMITS.tempSeconds, list: (r.checked.length ? r.checked : Object.keys(LIMITS.temps)).map((k) => `${name(k)} ${LIMITS.temps[k]} °C`).join(', ') });
  const deviation = { head: () => [t('start'), t('duration'), t('value'), t('target'), t('limit')], row: (e) => [goButton(e.start, e.end), span(e), withUnit(e.key, e.value), withUnit(e.key, e.target), `± ${withUnit(e.key, e.limit)}`] };
  const single = (sign) => ({ head: () => [t('signal'), t('start'), t('duration'), t('value'), t('limit')], row: (e) => [name(e.key), goButton(e.start, e.end), span(e), withUnit(e.key, e.value), `${sign}${number(e.limit)} ${signalInfo(e.key, lang).unit}`] });
  const views = {
    rail: { ...deviation, vars: LIMITS.rail }, boost: { ...deviation, vars: LIMITS.boost },
    temps: single(''), corrections: { ...single('± '), vars: LIMITS.correction },
    regens: {
      none: 'noRegens', head: () => [t('start'), t('duration'), t('soot'), t('maxTemp'), t('state')],
      row: (e) => [goButton(e.start, e.end), clock(e.end - e.start), `${number(e.sootStart, 1)} → ${number(e.sootEnd, 1)} g`, withUnit('13', e.maxTemp),
        [e.fromStart && t('openStart'), !e.complete && t('openEnd')].filter(Boolean).join(', ') || t('complete')],
    },
    errors: {
      none: 'noErrors', head: () => [t('reason'), t('request'), t('count'), t('first'), t('last')],
      row: (e) => [e.reason, e.request, number(e.count), goButton(e.first, e.first), goButton(e.last, e.last)],
    },
  };
  $('report').replaceChildren(...buildReport(trip).map((r) => {
    const v = views[r.id], box = el('div', {}, el('h3', {}, t(`r_${r.id}`)), el('p', { class: 'note' }, t(`l_${r.id}`, r.id === 'temps' ? temps(r) : v.vars)));
    if (!r.items) box.append(el('p', {}, t('notChecked')));
    else if (!r.items.length) box.append(el('p', {}, t(v.none || 'nothing')));
    else {
      box.append(table(v.head(), r.items.slice(0, MAX_ROWS).map(v.row)));
      if (r.items.length > MAX_ROWS) box.append(el('p', { class: 'note' }, t('more', { n: number(r.items.length - MAX_ROWS) })));
    }
    return box;
  }));
}

// ---- Start ----
function translate() {
  document.documentElement.lang = lang;
  document.title = `${t('title')} · BMW CIC Live Monitor`;
  for (const e of document.querySelectorAll('[data-i18n]')) e.textContent = t(e.dataset.i18n);
  for (const e of document.querySelectorAll('[data-i18n-label]')) { e.title = t(e.dataset.i18nLabel); e.ariaLabel = e.title; }
  $('language').textContent = t('language');
  showResult();
}

$('files').onchange = (e) => { open(e.target.files); e.target.value = ''; };
$('strip').onclick = download;
$('clear').onclick = closeAll;
$('trip').onchange = (e) => showTrip(state.result.trips[e.target.value]);
$('map-signal').onchange = (e) => { state.mapKey = e.target.value; map?.colorBy(state.mapKey); };
$('zoom').onclick = (e) => { const b = e.target.closest('[data-zoom]'); if (b) charts.zoom(b.dataset.zoom); };
$('language').onclick = () => { setLanguage(lang === 'es' ? 'en' : 'es'); translate(); };
matchMedia('(prefers-color-scheme: dark)').addEventListener('change', () => { if (state.trip) { showCharts(); showPulls(); } });

const hasFiles = (e) => e.dataTransfer?.types.includes('Files');
addEventListener('dragover', (e) => { if (hasFiles(e)) { e.preventDefault(); document.body.classList.add('dropping'); } });
addEventListener('dragleave', (e) => { if (!e.relatedTarget) document.body.classList.remove('dropping'); });
addEventListener('drop', (e) => { if (hasFiles(e)) { e.preventDefault(); document.body.classList.remove('dropping'); open(e.dataTransfer.files); } });

startLanguage();
translate();
