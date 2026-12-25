import uPlot from '../vendor/uplot/uPlot.esm.js';
import { el, css, COLORS } from './dom.js';
import { nearestIndex, stats, withGaps } from './calc.js';
import { signalInfo } from './signals.js';
import { t, lang, number, clock } from './i18n.js';

const FONT = '12px system-ui, sans-serif';
const axis = (extra) => ({
  stroke: css('--ink-2'), font: FONT, grid: { stroke: css('--grid'), width: 1 }, ticks: { stroke: css('--grid'), width: 1, size: 5 }, ...extra,
});
const TIME_STEPS = [1, 2, 5, 10, 15, 30, 60, 120, 300, 600, 900, 1800, 3600, 7200, 14400, 28800, 86400];

/** Keeps a chart as wide as its box. */
function fit(plot, box, height) {
  const ro = new ResizeObserver(() => { if (box.clientWidth) plot.setSize({ width: box.clientWidth, height }); });
  ro.observe(box);
  return () => { ro.disconnect(); plot.destroy(); };
}

/** One chart per group of signals, all with the same time range and cursor. */
export class ChartStack {
  constructor(root, onCursor) {
    this.root = root;
    this.onCursor = onCursor;
    this.panels = [];
    this.range = null;
    this.time = null;
  }

  show(trip, groups) {
    this.clear();
    this.trip = trip;
    const n = trip.times.length;
    this.full = [trip.times[0], n > 1 ? trip.times[n - 1] : trip.times[0] + 1];
    if (!this.range) this.range = this.full;
    for (const g of groups) this.#panel(g);
    this.root.replaceChildren(...(this.panels.length ? this.panels.map((p) => p.box) : [el('p', { class: 'note' }, t('noSelection'))]));
    for (const p of this.panels) this.#plot(p);
    this.#stats();
    if (this.time !== null) this.setCursor(this.time);
  }

  clear() {
    for (const p of this.panels) p.destroy?.();
    this.panels = [];
  }

  reset() { this.clear(); this.range = null; this.time = null; this.root.replaceChildren(); }

  #panel(group) {
    const lines = group.keys.map((key) => {
      const info = signalInfo(key, lang, this.trip.units);
      const cells = ['cursor', 'min', 'max', 'mean'].map(() => el('td'));
      // The colour belongs to the signal: it does not change when another one is missing.
      return { key, info, cells, color: css(COLORS[group.all.indexOf(key) % COLORS.length]) };
    });
    const head = [t('signal'), t('atCursor'), t('min'), t('max'), t('mean')];
    const legend = el('table', {}, el('thead', {}, el('tr', {}, ...head.map((h) => el('th', { scope: 'col' }, h)))),
      el('tbody', {}, ...lines.map((l) => el('tr', {},
        el('td', {}, el('span', { class: 'key', color: l.color }), l.info.name, l.info.unit ? ` (${l.info.unit})` : ''), ...l.cells))));
    const plotBox = el('div');
    this.panels.push({ lines, plotBox, box: el('div', { class: 'panel' }, legend, plotBox) });
  }

  #plot(p) {
    const height = 150;
    const data = withGaps(this.trip.times, p.lines.map((l) => this.trip.series[l.key]));
    const [min, max] = this.range;
    const flag = p.lines[0].key === '17';
    p.plot = new uPlot({
      width: p.plotBox.clientWidth || 600, height,
      legend: { show: false },
      scales: { x: { time: false, min, max }, y: flag ? { range: [0, 1] } : { range: { min: { pad: 0.1 }, max: { pad: 0.1 } } } },
      axes: [
        axis({ incrs: TIME_STEPS, space: 70, values: (u, v) => v.map(clock) }),
        axis({ size: 56, space: 28, values: (u, v, a, b, step) => v.map((x) => number(x, step >= 1 ? 0 : Math.min(3, Math.ceil(-Math.log10(step))))) }),
      ],
      series: [{}, ...p.lines.map((l) => ({ stroke: l.color, width: 2, points: { size: 5 }, paths: flag ? uPlot.paths.stepped({ align: 1 }) : undefined }))],
      cursor: {
        y: false, points: { size: 8 }, drag: { x: true, y: false, setScale: true },
        // The zoom is passed on by #zoomed: only the cursor goes through the group of charts.
        sync: { key: 'time', filters: { pub: (type) => type === 'mousemove' } },
      },
      hooks: {
        setScale: [(u, key) => { if (key === 'x') this.#zoomed(u); }],
        setCursor: [(u) => { if (u.cursor.event && u.cursor.idx != null) this.#moved(u.data[0][u.cursor.idx]); }],
      },
    }, data, p.plotBox);
    p.destroy = fit(p.plot, p.plotBox, height);
  }

  #zoomed(u) {
    const { min, max } = u.scales.x;
    if (min == null || (min === this.range[0] && max === this.range[1])) return;
    this.setRange(min, max);
  }

  setRange(from, to) {
    const [a, b] = this.full, width = Math.min(b - a, Math.max(2, to - from));
    const start = Math.min(b - width, Math.max(a, (from + to - width) / 2));
    this.range = [start, start + width];
    for (const p of this.panels) p.plot?.setScale('x', { min: start, max: start + width });
    this.#stats();
  }

  zoom(action) {
    if (!this.range) return;
    const [a, b] = this.range, w = b - a, middle = this.time >= a && this.time <= b && this.time !== null ? this.time : (a + b) / 2;
    if (action === 'all') this.setRange(...this.full);
    if (action === 'in') this.setRange(middle - w / 4, middle + w / 4);
    if (action === 'out') this.setRange(middle - w, middle + w);
    if (action === 'earlier') this.setRange(a - w / 2, b - w / 2);
    if (action === 'later') this.setRange(a + w / 2, b + w / 2);
  }

  #moved(time) {
    if (time === this.time) return;
    this.time = time;
    this.#values();
    this.onCursor(time);
  }

  /** Puts the cursor from outside (the map). With `reveal`, moves the range when it is out of view. */
  setCursor(time, reveal = false) {
    this.time = time;
    const [a, b] = this.range;
    if (reveal && (time < a || time > b)) this.setRange(time - (b - a) / 2, time + (b - a) / 2);
    for (const { plot } of this.panels) {
      const inside = time >= this.range[0] && time <= this.range[1];
      plot.batch(() => {}); // applies a pending range before the position is asked for
      plot.setCursor({ left: inside ? plot.valToPos(time, 'x') : -10, top: 10 }, false);
    }
    this.#values();
  }

  #values() {
    const i = nearestIndex(this.trip.times, this.time);
    for (const p of this.panels) for (const l of p.lines) l.cells[0].textContent = number(this.trip.series[l.key][i], l.info.digits);
  }

  #stats() {
    for (const p of this.panels) for (const l of p.lines) {
      const s = stats(this.trip.times, this.trip.series[l.key], ...this.range);
      ['min', 'max', 'mean'].forEach((k, n) => { l.cells[n + 1].textContent = number(s ? s[k] : NaN, l.info.digits); });
    }
  }
}

/** Power, torque or boost against RPM, one line per pull. Returns the function that removes it. */
export function rpmChart(box, lines, digits) {
  const ordered = lines.map((l) => {
    const x = [], y = [];
    for (const p of l.points) if (x[x.length - 1] !== p.rpm) { x.push(p.rpm); y.push(p.value); }
    return [x, y];
  });
  const plot = new uPlot({
    width: box.clientWidth || 300, height: 230,
    legend: { show: false },
    scales: { x: { time: false } },
    axes: [axis({ space: 60, values: (u, v) => v.map((x) => number(x)) }), axis({ size: 50, values: (u, v) => v.map((x) => number(x, digits)) })],
    series: [{}, ...lines.map((l) => ({ stroke: l.color, width: 2, spanGaps: true, points: { show: true, size: 6, fill: l.color } }))],
    cursor: { y: false, drag: { x: false, y: false } },
    hooks: {
      setCursor: [(u) => {
        const out = box.nextElementSibling, i = u.cursor.idx;
        if (!out) return;
        const at = i == null ? [] : lines.map((l, k) => (u.data[k + 1][i] == null ? null : `${l.name}: ${number(u.data[k + 1][i], digits)}`)).filter(Boolean);
        out.textContent = at.length ? `${number(u.data[0][i])} rpm · ${at.join(' · ')}` : '\u00a0';
      }],
    },
  }, uPlot.join(ordered), box);
  return fit(plot, box, 230);
}
