// What is being designed, and the only way to change it.
import { lang } from '../analyzer/i18n.js';
import { $ } from '../analyzer/dom.js';
import { SIGNALS } from '../analyzer/signals.js';
import { TEXT } from './i18n.js';
import { CATALOG } from './catalog.js';
import { ANY, carSignals } from './cars.js';
import * as M from './model.js';

const KEY = 'cic-live-screens', VIEW = 'cic-live-editor';
export const S = {
  model: M.empty(), mode: 'pages', at: { pages: 0, lists: 0 },
  picked: -1, target: null, // the widget selected, or the empty cell that waits for a value
  car: '', width: 1280, playing: true, live: null, engines: {}, signals: null,
};
export const hooks = { render() {} };
let past = [], future = [], group = '';

export const t = (key, vars = {}) => TEXT[lang][key].replace(/\{(\w+)\}/g, (_, k) => vars[k]);
export const plural = (key, n) => TEXT[lang][key][n === 1 ? 0 : 1].replace('{n}', n);
export const reason = (e) => TEXT[lang].errors[e.code] || TEXT[lang].errors[2];

export const page = () => S.mode === 'pages' ? S.model.pages[S.at.pages] : undefined;
export const list = () => S.mode === 'lists' ? S.model.lists[S.at.lists] : undefined;
/** The page, if its elements can be changed. */
export const own = () => { const p = page(); return p && !p.stock ? p : undefined; };
export const picked = () => own()?.widgets[S.picked];

const id = (key) => S.live.signals.indexOf(key);
export const has = (key) => !S.signals || S.signals.any.has(id(key));
export const doubtful = (key) => has(key) && !!S.signals && !S.signals.all.has(id(key));
export const nameOf = (key) => CATALOG[key][lang];
export const unitOf = (key) => key === 'power' ? S.live.unit(id(key)) : SIGNALS[id(key)].unit;
/** The name that the car gives it in the BMW lists, and a value to show there. */
export const labelOf = (key) => SIGNALS[id(key)][lang];
export const sampleOf = (key) => key === 'regen' ? t('inactive') : `${CATALOG[key].scale[2].toFixed(SIGNALS[id(key)].digits)} ${unitOf(key)}`;
export const noteOf = (key) => CATALOG[key].note?.[lang === 'es' ? 0 : 1] ?? '';
export const kindOf = (key) => CATALOG[key].kind;
export const stockName = (s) => t(s === 'dpf' && S.signals && !S.signals.diesel ? 's_dpf_petrol' : 's_' + s);
export const widgetName = (w) => w.kind === 'text' ? w.text : w.signals.map(nameOf).join(', ');
export const carName = () => !S.car || ANY.includes(S.car) ? t('any_' + S.car) : S.car;

let timer;
export function say(text, bad = false) {
  const e = $('toast');
  clearTimeout(timer); e.textContent = text; e.className = bad ? 'bad' : ''; e.hidden = !text;
  if (text) timer = setTimeout(() => { e.hidden = true; }, 7000);
}

/** Runs a change, which can be undone. It may return false to refuse. Changes with the same name in a row are undone as one;
 *  they come from a field in use, so the inspector is left alone. */
export function change(what, name = '') {
  const before = M.copy(S.model);
  if (what() === false) { S.model = before; return false; }
  commit(before, name);
  hooks.render(name ? 'typing' : '');
  return true;
}
export function commit(before, name = '') {
  if (JSON.stringify(before) !== JSON.stringify(S.model)) {
    if (!name || name !== group) { past.push(before); if (past.length > 100) past.shift(); }
    future = []; group = name;
  }
  keep();
}
export const canUndo = () => past.length > 0, canRedo = () => future.length > 0;
function step(from, to) {
  if (!from.length) return;
  to.push(M.copy(S.model)); S.model = from.pop(); S.picked = -1; S.target = null; group = ''; keep(); hooks.render();
}
export const undo = () => step(past, future), redo = () => step(future, past);

const store = (key, value) => { try { localStorage.setItem(key, JSON.stringify(value)); } catch { /* private mode: only this visit */ } };
const keep = () => store(KEY, S.model);
export const keepView = () => store(VIEW, { car: S.car, width: S.width, playing: S.playing });
/** Brings back the last visit. false = there was none. */
export function restore() {
  try {
    const view = JSON.parse(localStorage.getItem(VIEW)) ?? {};
    if (typeof view.car === 'string' && (ANY.includes(view.car) || carSignals(view.car, S.engines))) S.car = view.car;
    if (view.width === 800) S.width = 800;
    if (typeof view.playing === 'boolean') S.playing = view.playing;
  } catch { /* from another version */ }
  try {
    const saved = JSON.parse(localStorage.getItem(KEY)), text = saved && M.write(saved);
    if (saved && M.write(M.parse(text)) === text && (saved.pages.length || saved.lists.length)) { S.model = saved; return true; }
  } catch { /* nothing kept, or from another version */ }
  return false;
}
/** Keeps the selection inside what there is. */
export function settle() {
  for (const k of ['pages', 'lists']) S.at[k] = Math.max(0, Math.min(S.at[k], S.model[k].length - 1));
  if (!picked()) S.picked = -1;
  if (!own() || S.picked >= 0) S.target = null;
}
export function open(index, mode = S.mode) { S.mode = mode; if (mode !== 'alerts') S.at[mode] = index; S.picked = -1; S.target = null; hooks.render(); }

/* ---- Changes that more than one part of the editor makes ---- */
export function addPage(p) {
  change(() => { S.model.pages.splice(S.at.pages + 1, 0, p); S.mode = 'pages'; S.at.pages = Math.min(S.at.pages + 1, S.model.pages.length - 1); S.picked = -1; });
}
export function addList() {
  change(() => { S.model.lists.push({ title: `${t('newList')} ${S.model.lists.length + 1}`, values: [] }); S.at.lists = S.model.lists.length - 1; });
}
export function move(all, from, to) { all.splice(to, 0, ...all.splice(from, 1)); }
export function setSignal(w, key) {
  w.signals = [key];
  for (const o of ['min', 'max', 'z1', 'z2']) delete w[o]; // the scale was for the other one
}
/** Adds an element where it was asked for, or in the first free place. A signal without room for its usual element comes as a number. */
export function addWidget(kind, key) {
  const p = own();
  if (!p) return false;
  if (p.widgets.length >= M.MAX_WIDGETS) { say(t('tooMany', { n: M.MAX_WIDGETS }), true); return false; }
  const kinds = kind === 'number' || !key || kind === 'shift' || kind === 'chart' ? [kind] : [kind, 'number'];
  for (const k of kinds) {
    const box = S.target ? M.placeAt(p, k, S.target) : M.place(p, k);
    if (!box) continue;
    change(() => { p.widgets.push({ kind: k, ...box, ...(k === 'text' ? { text: 'BMW' } : { signals: [key] }) }); S.picked = p.widgets.length - 1; });
    return true;
  }
  const less = kinds.at(-1), room = !S.target && M.makeRoom(p, less);
  if (room) {
    const name = widgetName(p.widgets[room.cut]);
    change(() => { p.widgets = [...room.widgets, { kind: less, ...room.box, ...(less === 'text' ? { text: 'BMW' } : { signals: [key] }) }]; S.picked = p.widgets.length - 1; });
    say(t('madeRoom', { name }));
    return true;
  }
  say(t(S.target ? 'noFit' : 'full'), true);
  return false;
}
export function removeWidget(i) { change(() => { own().widgets.splice(i, 1); S.picked = -1; }); }
