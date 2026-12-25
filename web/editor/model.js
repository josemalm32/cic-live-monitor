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

const overlap = (a, b) => a.x < b.x + b.w && b.x < a.x + a.w && a.y < b.y + b.h && b.y < a.y + a.h;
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
