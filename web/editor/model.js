// The screens file as objects. The app itself decides what is valid (web/wasm); this only reads and writes it.
export const COLS = 12, ROWS = 6, MAX_PAGES = 8, MAX_WIDGETS = 12, MAX_LISTS = 6, MAX_VALUES = 20;
export const TITLE = 23, LIST_TITLE = 47;
/** Smallest size, size when added and most of them on one page. */
export const KINDS = {
  gauge: { min: [3, 3], size: [4, 5], most: 2, scale: true, zones: true, signals: 1 },
  number: { min: [2, 1], size: [3, 2], most: 12, signals: 1 },
  bar: { min: [2, 1], size: [4, 2], most: 12, scale: true, signals: 1 },
  shift: { min: [3, 1], size: [12, 1], most: 1, scale: true, zones: true, signals: 1 },
  chart: { min: [4, 2], size: [6, 4], most: 1, signals: 3 },
  text: { min: [1, 1], size: [3, 1], most: 12, signals: 0 },
};
export const STOCK = ['drive', 'engine', 'dpf', 'charts'];
export const ALERTS = { coolant: 180, oil: 180, boost: 4 };
const OPTIONS = ['min', 'max', 'z1', 'z2'];

export const empty = () => ({ alerts: {}, pages: [], lists: [] });
export const copy = (o) => JSON.parse(JSON.stringify(o));

/** Words of one line; the quoted ones keep their spaces. */
function words(line) {
  const out = [];
  for (const m of line.matchAll(/\s*(?:"([^"]*)"|(#.*)|([^\s"]+))/g)) {
    if (m[2] !== undefined) break;
    out.push(m[1] ?? m[3]);
  }
  return out;
}

/** Reads a file that the app has accepted. */
export function parse(text) {
  const model = empty();
  let page, list;
  for (const line of text.replace(/^\uFEFF/, '').split(/\r?\n/)) {
    const [word, ...rest] = words(line);
    if (!word || word === 'LIVESCREENS') continue;
    if (word === 'alert') model.alerts[rest[0]] = Number(rest[1]);
    else if (word === 'page') model.pages.push(page = { title: rest[0], widgets: [] });
    else if (word === 'stock') model.pages.push({ stock: rest[0] });
    else if (word === 'list') model.lists.push(list = { title: rest[0], values: [] });
    else if (word === 'value') list.values.push(rest[0]);
    else if (KINDS[word]) {
      const [what, x, y, w, h, ...options] = rest;
      const widget = { kind: word, x: +x, y: +y, w: +w, h: +h };
      if (word === 'text') widget.text = what; else widget.signals = what.split(',');
      for (const o of options) {
        const [name, value] = o.split('=');
        widget[name] = name === 'color' ? value.toLowerCase() : Number(value);
      }
      page.widgets.push(widget);
    }
  }
  return model;
}

const plain = (v) => String(Number(Number(v).toFixed(4))); // the app takes no exponents
export const asciiTitle = (s) => s.normalize('NFD').replace(/[^\x20-\x7e]|"/g, '').slice(0, TITLE);
export function listTitle(s) {
  let out = '';
  for (const c of s.replace(/["\u0000-\u001f\u007f]/g, '')) {
    if (new TextEncoder().encode(out + c).length > LIST_TITLE) break;
    out += c;
  }
  return out;
}

function widgetLine(w) {
  const line = [w.kind, w.kind === 'text' ? `"${w.text}"` : w.signals.join(','), w.x, w.y, w.w, w.h];
  for (const o of OPTIONS) if (Number.isFinite(w[o])) line.push(`${o}=${plain(w[o])}`);
  if (w.color) line.push(`color=${w.color}`);
  return line.join(' ');
}

export function write(model) {
  const out = ['LIVESCREENS 1'];
  for (const [name, value] of Object.entries(model.alerts)) if (Number.isFinite(value)) out.push(`alert ${name} ${plain(value)}`);
  for (const p of model.pages) {
    if (p.stock) out.push(`stock ${p.stock}`);
    else out.push(`page "${p.title}"`, ...p.widgets.map(widgetLine));
  }
  for (const l of model.lists) out.push(`list "${l.title}"`, ...l.values.map((v) => `value ${v}`));
  return out.join('\n') + '\n';
}

export const overlap = (a, b) => a.x < b.x + b.w && b.x < a.x + a.w && a.y < b.y + b.h && b.y < a.y + a.h;
/** Whether a box fits on the page, leaving out the widget it belongs to. */
export function fits(page, box, kind, self) {
  const [w, h] = KINDS[kind].min;
  return box.w >= w && box.h >= h && box.x >= 0 && box.y >= 0 && box.x + box.w <= COLS && box.y + box.h <= ROWS &&
    page.widgets.every((o) => o === self || !overlap(o, box));
}
/** Free place for a new widget: its usual size if there is room, smaller if not. null = none. */
export function place(page, kind) {
  const { min, size, most } = KINDS[kind];
  if (page.widgets.length >= MAX_WIDGETS || page.widgets.filter((w) => w.kind === kind).length >= most) return null;
  for (let w = size[0], h = size[1]; ; w = Math.max(min[0], w - 1), h = Math.max(min[1], h - 1)) {
    for (let y = 0; y + h <= ROWS; y++) for (let x = 0; x + w <= COLS; x++) {
      const box = { x, y, w, h };
      if (fits(page, box, kind)) return box;
    }
    if (w === min[0] && h === min[1]) return null;
  }
}
const inside = (b) => b.x >= 0 && b.y >= 0 && b.x + b.w <= COLS && b.y + b.h <= ROWS;
const cells = ({ x, y, w, h }) => ({ x, y, w, h });

/** The free place of the size of a box that is nearest to it. */
function nearest(taken, box) {
  let best = null, least = Infinity;
  for (let y = 0; y + box.h <= ROWS; y++) for (let x = 0; x + box.w <= COLS; x++) {
    const far = (x - box.x) ** 2 + (y - box.y) ** 2, spot = { x, y, w: box.w, h: box.h };
    if (far < least && !taken.some((o) => overlap(o, spot))) { best = spot; least = far; }
  }
  return best;
}
/** Puts a widget in a box and moves the ones in the way to the nearest free place. The new widgets, or null if they do not fit. */
export function arrange(widgets, index, box) {
  const [w, h] = KINDS[widgets[index].kind].min;
  if (!inside(box) || box.w < w || box.h < h) return null;
  const out = widgets.map((o) => ({ ...o })), taken = [box], hit = [];
  Object.assign(out[index], cells(box));
  widgets.forEach((o, i) => { if (i !== index) if (overlap(o, box)) hit.push(i); else taken.push(o); });
  hit.sort((a, b) => widgets[b].w * widgets[b].h - widgets[a].w * widgets[a].h);
  for (const i of hit) {
    const spot = nearest(taken, widgets[i]);
    if (!spot) return null;
    Object.assign(out[i], spot); taken.push(spot);
  }
  return out;
}
const count = (widgets, kind) => widgets.filter((w) => w.kind === kind).length;
/** Turns a widget into another kind, growing it if it has to. The new widgets, or null. */
export function convert(widgets, index, kind) {
  const from = widgets[index], { min, most, scale, zones, signals } = KINDS[kind];
  if (kind === from.kind) return widgets;
  if (count(widgets, kind) >= most) return null;
  const next = { kind, ...cells(from), signals: from.signals.slice(0, signals) };
  if (from.color) next.color = from.color;
  if (scale) for (const o of zones ? OPTIONS : ['min', 'max']) if (from[o] !== undefined) next[o] = from[o];
  const all = widgets.map((o, i) => i === index ? next : o);
  const w = Math.max(from.w, min[0]), h = Math.max(from.h, min[1]);
  for (let up = 0; up <= h - from.h; up++) for (let back = 0; back <= w - from.w; back++) {
    const done = arrange(all, index, { x: from.x - back, y: from.y - up, w, h });
    if (done) return done;
  }
  return null;
}
/** Free place that covers a cell, as near to the usual size as there is room for. */
export function placeAt(page, kind, cell) {
  const { min, size, most } = KINDS[kind];
  if (page.widgets.length >= MAX_WIDGETS || count(page.widgets, kind) >= most) return null;
  let best = null, area = 0;
  for (let h = size[1]; h >= min[1]; h--) for (let w = size[0]; w >= min[0]; w--) {
    if (w * h <= area) continue;
    for (let y = cell.y; y > cell.y - h && !(best && w * h <= area); y--) for (let x = cell.x; x > cell.x - w; x--) {
      if (fits(page, { x, y, w, h }, kind)) { best = { x, y, w, h }; area = w * h; break; }
    }
  }
  return best;
}
/** Room on a full page: cuts one element in two and gives a part to the new one. {widgets, box, cut}, or null.
 *  Dials, charts and shift lights are only cut when nothing else can be. */
export function makeRoom(page, kind) {
  const { min: [w, h], most } = KINDS[kind];
  if (page.widgets.length >= MAX_WIDGETS || count(page.widgets, kind) >= most) return null;
  let best = null;
  page.widgets.forEach((o, i) => {
    const [least, low] = KINDS[o.kind].min, big = ['gauge', 'chart', 'shift'].includes(o.kind) ? 0 : 100;
    const consider = (kept, box) => {
      if (kept.w < least || kept.h < low || box.w < w || box.h < h) return;
      const score = big + Math.min(kept.w * kept.h, box.w * box.h) - (kept.w === o.w ? 0 : 0.5);
      if (!best || score > best.score) best = { score, box, cut: i, widgets: page.widgets.map((q, k) => k === i ? { ...q, ...kept } : { ...q }) };
    };
    for (let n = 1; n < o.h; n++) consider({ ...cells(o), h: n }, { x: o.x, y: o.y + n, w: o.w, h: o.h - n });
    for (let n = 1; n < o.w; n++) consider({ ...cells(o), w: n }, { x: o.x + n, y: o.y, w: o.w - n, h: o.h });
  });
  return best;
}
/** Whether a scale is one the app takes. */
export const goodScale = ({ min = 0, max, z1, z2 }) => Number.isFinite(max) && min < max &&
  (z1 === undefined && z2 === undefined || min <= z1 && z1 <= z2 && z2 <= max);
