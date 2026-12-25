// Ready-made pages. Each one says what it wants and compose() lays it out with what the engine gives,
// so no page has holes or values that the car lacks.
import { COLS, ROWS, TITLE, asciiTitle } from './model.js';

const D = (id, es, en, title, need, want) => ({ id, es, en, title, need, ...want });
export const DESIGNS = [
  D('sport', ['Deportiva', 'Relojes, potencia y luces de cambio'], ['Sport', 'Dials, power and shift lights'], ['Deportiva', 'Sport'], ['rpm'],
    { gauges: ['rpm', 'boost', 'coolant'], items: ['power', 'torque', 'oil', 'coolant', 'iat', 'maf'], most: 4, shift: true }),
  D('daily', ['Día a día', 'Las temperaturas de un vistazo'], ['Everyday', 'Temperatures at a glance'], ['Diario', 'Everyday'], ['coolant'],
    { gauges: ['coolant', 'oil'], items: ['iat', 'boost', 'rpm', 'maf'], most: 3 }),
  D('big', ['Números grandes', 'Pocos datos, fáciles de leer'], ['Big numbers', 'A few values, easy to read'], ['Datos', 'Values'], ['rpm', 'coolant'],
    { items: ['rpm', 'boost', 'power', 'oil', 'coolant', 'torque', 'iat', 'maf'], most: 6, kind: 'number' }),
  D('dpf', ['Filtro de partículas', 'Hollín, ceniza y regeneración'], ['Particle filter', 'Soot, ash and regeneration'], ['DPF', 'DPF'], ['soot'],
    { items: ['soot', 'ash', 'egt_dpf', 'regen', 'regen_distance', 'dpf_diff'], most: 6 }),
  D('turbo', ['Turbo', 'Lo que pide el motor y lo que hay'], ['Turbo', 'What the engine asks for and what it gets'], ['Turbo', 'Turbo'], ['boost', 'map'],
    { gauges: ['boost'], items: ['map', 'boost_target', 'maf', 'iat', 'wastegate', 'throttle', 'baro'], most: 6 }),
  D('mix', ['Mezcla y encendido', 'Lambda, avance y mariposa'], ['Mixture and ignition', 'Lambda, advance and throttle'], ['Mezcla', 'Mixture'], ['ignition'],
    { gauges: ['rpm'], items: ['ignition', 'throttle', 'lambda1', 'lambda2', 'fuel_low', 'rail', 'iat'], most: 6 }),
  D('trace', ['Gráfica', 'Cómo cambian los datos en el tiempo'], ['Chart', 'How the values change over time'], ['Grafica', 'Chart'], ['rpm', 'coolant'],
    { chart: ['boost', 'coolant', 'oil', 'iat'], items: ['boost', 'oil', 'coolant', 'rpm'], most: 3, kind: 'number' }),
  D('injectors', ['Inyectores', 'La corrección de cada cilindro'], ['Injectors', 'The correction of each cylinder'], ['Inyectores', 'Injectors'], ['corr1'],
    { items: ['corr1', 'corr2', 'corr3', 'corr4', 'corr5', 'corr6'], most: 6, kind: 'number' }),
];

const split = (total, parts) => Array.from({ length: parts }, (_, i) => Math.ceil(total * (i + 1) / parts) - Math.ceil(total * i / parts));
/** Fills a box with n cells of the best proportions. */
export function tile(n, x, y, w, h) {
  let best;
  for (let cols = 1; cols <= Math.floor(w / 2); cols++) {
    const rows = Math.ceil(n / cols);
    if (rows > h) continue;
    const score = Math.min(Math.floor(w / cols), 2 * Math.floor(h / rows)) - (cols * rows - n) * 0.6;
    if (!best || score > best.score) best = { cols, rows, score };
  }
  const out = [], heights = split(h, best.rows);
  for (let r = 0, top = y; r < best.rows; top += heights[r++]) {
    const widths = split(w, Math.min(best.cols, n - out.length));
    for (let c = 0, left = x; c < widths.length; left += widths[c++]) out.push({ x: left, y: top, w: widths[c], h: heights[r] });
  }
  return out;
}

/** The page of a design for an engine, or null if the engine lacks what it is about. */
export function compose(design, has, spanish, kindOf) {
  if (!design.need.every(has)) return null;
  const widgets = [], used = new Set(), height = design.shift ? ROWS - 1 : ROWS;
  let left = 0;
  if (design.chart) {
    const signals = design.chart.filter(has).slice(0, 3);
    widgets.push({ kind: 'chart', x: 0, y: 0, w: 8, h: height, signals }); left = 8;
  }
  for (const s of (design.gauges ?? []).filter(has).slice(0, 2)) {
    widgets.push({ kind: 'gauge', x: left, y: 0, w: 4, h: height, signals: [s] }); left += 4; used.add(s);
  }
  const items = design.items.filter((s) => has(s) && !used.has(s)).slice(0, design.most);
  if (items.length) tile(items.length, left, 0, COLS - left, height).forEach((box, i) =>
    widgets.push({ kind: design.kind ?? (kindOf(items[i]) === 'bar' ? 'bar' : 'number'), ...box, signals: [items[i]] }));
  if (design.shift) widgets.push({ kind: 'shift', x: 0, y: ROWS - 1, w: COLS, h: 1, signals: ['rpm'] });
  // Nothing but a dial or two would leave half of the screen empty.
  if (!items.length) widgets.filter((w) => w.kind === 'gauge').forEach((w, i, all) => { w.w = COLS / all.length; w.x = i * w.w; });
  return { title: asciiTitle(design.title[spanish ? 0 : 1]).slice(0, TITLE), widgets };
}
