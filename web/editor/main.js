import { $, el } from '../analyzer/dom.js';
import { SIGNALS } from '../analyzer/signals.js';
import { startLanguage, setLanguage, lang } from '../analyzer/i18n.js';
import { TEXT } from './i18n.js';
import { TEMPLATES } from './templates.js';
import { openPreview } from './preview.js';
import { zip } from './zip.js';
import * as M from './model.js';

const KEY = 'cic-live-screens', USB = 'CFW_DATA/n57-monitor/screens.txt';
const t = (key, vars = {}) => TEXT[lang][key].replace(/\{(\w+)\}/g, (_, k) => vars[k]);
let model = M.empty(), past = [], future = [];
let current = { type: 'page', index: 0 }, picked = -1; // what is on the stage, and the widget selected on it
let live, engines = {}, playing = false, clock = 40000, width = 1280, loaded = '';

const signalId = (key) => live.signals.indexOf(key);
const has = (key) => !$('engine').value || engines[$('engine').value].includes(signalId(key));
function signalName(key) {
  const s = SIGNALS[signalId(key)];
  return s ? s[lang] + (s.unit && !['rpm', ''].includes(s.unit) ? ` (${s.unit})` : '') : key;
}
const page = () => current.type === 'page' ? model.pages[current.index] : undefined;
const list = () => current.type === 'list' ? model.lists[current.index] : undefined;

function say(text, bad = false) { $('message').textContent = text; $('message').className = bad ? 'bad' : ''; }
const reason = (e) => TEXT[lang].errors[e.code] || TEXT[lang].errors[2];

/** Runs a change of the design, which can be undone. The change may return false to refuse. */
function change(what, quiet) {
  const before = M.copy(model);
  if (what() === false) { model = before; return false; }
  if (JSON.stringify(before) !== JSON.stringify(model)) { past.push(before); if (past.length > 100) past.shift(); future = []; }
  if (!quiet) say('');
  keep(); render();
  return true;
}
function keep() { try { localStorage.setItem(KEY, JSON.stringify(model)); } catch { /* private mode: only this visit */ } }
function step(from, to) {
  if (!from.length) return;
  to.push(M.copy(model)); model = from.pop(); picked = -1; keep(); render();
}
function replace(next, note) {
  change(() => { model = next; current = { type: model.pages.length || !model.lists.length ? 'page' : 'list', index: 0 }; picked = -1; });
  say(note ?? '');
}

/* ---- Preview ---- */
/** The pages that have something: the app takes no empty ones. */
const drawable = () => ({ alerts: {}, lists: [], pages: model.pages.filter((p) => p.stock || (p.widgets.length && p.title.trim() && p.widgets.every((w) => w.kind !== 'text' || w.text.trim()))) });
function draw(force) {
  if (!live || current.type !== 'page') return;
  const context = $('canvas').getContext('2d'), p = page(), shown = drawable(), text = M.write(shown);
  if (shown.pages.length && text !== loaded) {
    const error = live.load(text);
    if (error) { say(reason(error), true); return; }
    loaded = text;
  }
  const at = p ? shown.pages.indexOf(p) : 0;
  if (at < 0) { context.fillStyle = '#000'; context.fillRect(0, 0, width, 480); return; }
  live.drive(clock);
  // Without pages of its own the file leaves the standard ones: Driving is the first.
  live.draw(context, !p ? 0 : p.stock ? M.STOCK.indexOf(p.stock) : 6 + at, clock, force);
}
function useEngine() {
  const name = $('engine').value;
  live.engine(name ? engines[name] : live.signals.keys(), !name || /^D(DE|[5-8]\d)/.test(name));
  for (let i = 0; i < 60; i++) live.drive(clock += 1000); // something for the charts
}
let last = 0;
function tick(now) {
  if (!playing) return;
  requestAnimationFrame(tick);
  if (now - last < 66) return;
  clock += last ? Math.min(now - last, 500) : 66; last = now;
  draw();
}

/* ---- Outline ---- */
function row(title, active, index, all, open) {
  const move = (by) => change(() => {
    all.splice(index + by, 0, ...all.splice(index, 1)); current.index = index + by; picked = -1;
  });
  const type = all === model.pages ? 'page' : 'list';
  const button = (label, text, disabled, onclick) => el('button', { type: 'button', title: t(label), 'aria-label': `${t(label)}: ${title}`, disabled, onclick }, text);
  return el('div', { class: 'item' },
    el('button', { type: 'button', 'aria-current': String(active), onclick: open }, title || '—'),
    button('up', '↑', index === 0, () => { current = { type, index }; move(-1); }),
    button('down', '↓', index === all.length - 1, () => { current = { type, index }; move(1); }),
    button('remove', '×', false, () => change(() => {
      all.splice(index, 1); picked = -1;
      current = { type, index: Math.max(0, Math.min(index, all.length - 1)) };
      if (!all.length) current = { type: 'page', index: 0 };
    })));
}
function outline() {
  const open = (type, index) => () => { current = { type, index }; picked = -1; render(); };
  $('page-list').replaceChildren(...model.pages.map((p, i) => row(p.stock ? t('s_' + p.stock) : p.title,
    current.type === 'page' && current.index === i, i, model.pages, open('page', i))));
  if (!model.pages.length) $('page-list').append(el('p', { class: 'note' }, t('noPages')));
  $('list-list').replaceChildren(...model.lists.map((l, i) => row(l.title, current.type === 'list' && current.index === i, i, model.lists, open('list', i))));
  if (!model.lists.length) $('list-list').append(el('p', { class: 'note' }, t('noLists')));
  const free = M.STOCK.filter((s) => !model.pages.some((p) => p.stock === s));
  $('add-stock').replaceChildren(el('option', { value: '' }, t('stockPage')), ...free.map((s) => el('option', { value: s }, t('s_' + s))));
  $('add-page').disabled = $('add-stock').disabled = model.pages.length >= M.MAX_PAGES;
  $('add-list').disabled = model.lists.length >= M.MAX_LISTS;
  $('alerts').replaceChildren(...Object.entries(M.ALERTS).map(([name, most]) => numberField(t('a_' + name), model.alerts[name], (v) => {
    if (v === undefined) delete model.alerts[name]; else model.alerts[name] = Math.min(most, Math.max(0, v));
  }, { min: 0, max: most, step: name === 'boost' ? 0.1 : 1 })));
}

/* ---- Stage ---- */
function boxes() {
  const p = page(), g = live.grid, view = $('grid');
  const pct = (v, of) => `${v / of * 100}%`;
  Object.assign(view.style, { left: pct(g.left, width), top: pct(g.top, 480), width: pct(g.cellWidth * M.COLS, width), height: pct(g.cellHeight * M.ROWS, 480) });
  view.className = p && !p.stock ? 'on' : '';
  view.replaceChildren(...(p && !p.stock ? p.widgets : []).map((w, i) => {
    const what = w.kind === 'text' ? w.text : w.signals.map(signalName).join(', ');
    const box = el('button', { type: 'button', class: 'box' + (i === picked ? ' picked' : ''), 'aria-label': `${t(w.kind)}: ${what}`, 'aria-pressed': String(i === picked) }, el('span', { class: 'corner' }));
    locate(box, w);
    box.onpointerdown = (e) => drag(e, box, w, i);
    box.onclick = (e) => { if (e.detail === 0) pick(i); }; // keyboard; the pointer has already done it
    box.onkeydown = (e) => keys(e, w, i);
    return box;
  }));
}
function locate(box, b) {
  Object.assign(box.style, { left: `${b.x / M.COLS * 100}%`, top: `${b.y / M.ROWS * 100}%`, width: `${b.w / M.COLS * 100}%`, height: `${b.h / M.ROWS * 100}%` });
}
function pick(i) { picked = i; render(); $('grid').children[i]?.focus(); }
function drag(e, box, w, i) {
  if (e.button) return;
  e.preventDefault();
  const size = e.target.className === 'corner', cell = $('grid').getBoundingClientRect(), from = { x: e.clientX, y: e.clientY };
  let to = { x: w.x, y: w.y, w: w.w, h: w.h };
  const start = { ...to };
  box.setPointerCapture(e.pointerId);
  box.onpointermove = (m) => {
    const dx = Math.round((m.clientX - from.x) / cell.width * M.COLS), dy = Math.round((m.clientY - from.y) / cell.height * M.ROWS);
    const next = size ? { ...start, w: start.w + dx, h: start.h + dy } : { ...start, x: start.x + dx, y: start.y + dy };
    if (M.fits(page(), next, w.kind, w)) { to = next; locate(box, to); }
  };
  box.onpointerup = box.onpointercancel = (u) => {
    box.onpointermove = box.onpointerup = box.onpointercancel = null;
    picked = i;
    if (u.type === 'pointerup') change(() => { Object.assign(w, to); }); else render();
    $('grid').children[i]?.focus({ preventScroll: true });
  };
}
function keys(e, w, i) {
  const by = { ArrowLeft: [-1, 0], ArrowRight: [1, 0], ArrowUp: [0, -1], ArrowDown: [0, 1] }[e.key];
  if (by) {
    e.preventDefault();
    const next = e.shiftKey ? { x: w.x, y: w.y, w: w.w + by[0], h: w.h + by[1] } : { x: w.x + by[0], y: w.y + by[1], w: w.w, h: w.h };
    picked = i;
    if (M.fits(page(), next, w.kind, w)) change(() => { Object.assign(w, next); });
    $('grid').children[i]?.focus();
  } else if (e.key === 'Delete' || e.key === 'Backspace') { e.preventDefault(); removeWidget(i); }
}
function removeWidget(i) { change(() => { page().widgets.splice(i, 1); picked = -1; }); }
function addWidget(kind) {
  const p = page(), box = M.place(p, kind);
  if (!box) { say(t('full'), true); return; }
  const used = new Set(p.widgets.flatMap((w) => w.signals ?? []));
  const wanted = ({ gauge: ['rpm', 'boost'], shift: ['rpm'], chart: ['rpm'] }[kind] ?? []).concat(['oil', 'coolant', 'power', 'torque', 'boost', 'rail', 'iat', 'maf', 'rpm']);
  const signal = (kind === 'shift' ? 'rpm' : wanted.find((s) => has(s) && !used.has(s))) ?? wanted.find(has) ?? 'rpm';
  change(() => {
    p.widgets.push({ kind, ...box, ...(kind === 'text' ? { text: 'BMW' } : { signals: [signal] }) });
    picked = p.widgets.length - 1;
  });
}
function stage() {
  const p = page(), l = list();
  $('view').hidden = !!l; $('list-view').hidden = !l;
  $('add-widgets').hidden = $('help').hidden = !p || !!p.stock;
  if (l) {
    $('list-view').replaceChildren(el('h3', {}, l.title || '—'), ...l.values.map((v) => el('p', {}, `${SIGNALS[signalId(v)][lang]}: --`)));
  } else { boxes(); draw(true); }
  for (const b of $('add-widgets').querySelectorAll('button')) b.disabled = !!p && !p.stock && !M.place(p, b.dataset.kind);
  const missing = [...new Set(p?.stock ? [] : (p?.widgets.flatMap((w) => w.signals ?? []) ?? l?.values ?? []))].filter((s) => !has(s));
  $('missing').textContent = missing.length ? `${t('missing')} ${missing.map(signalName).join(', ')}.` : '';
  $('play').textContent = t(playing ? 'pause' : 'play');
}

/* ---- Properties ---- */
const field = (label, input) => el('label', { class: 'field' }, el('span', {}, label), input);
function numberField(label, value, set, props = {}) {
  const input = el('input', { type: 'number', step: 'any', placeholder: t('usual'), ...props, value: value ?? '' });
  input.onchange = () => change(() => set(input.value === '' || !Number.isFinite(input.valueAsNumber) ? undefined : input.valueAsNumber));
  return field(label, input);
}
function textField(label, value, clean, set) {
  const input = el('input', { type: 'text', value });
  input.onchange = () => change(() => set(clean(input.value)));
  return field(label, input);
}
function signalField(label, value, set, optional) {
  const select = el('select', {}, optional ? el('option', { value: '' }, t('none')) : null,
    ...live.signals.map((s) => el('option', { value: s, selected: s === value }, signalName(s) + (has(s) ? '' : ` · ${t('missingTag')}`))));
  select.onchange = () => change(() => set(select.value));
  return field(label, select);
}
function widgetFields(w) {
  const kind = M.KINDS[w.kind], out = [el('h2', {}, t(w.kind))];
  if (w.kind === 'text') out.push(textField(t('words'), w.text, M.asciiTitle, (v) => { if (!v.trim()) return false; w.text = v; }));
  else if (w.kind === 'chart') {
    for (let k = 0; k < Math.min(3, w.signals.length + 1); k++) out.push(signalField(t(['signal', 'signal2', 'signal3'][k]), w.signals[k], (v) => {
      if (v && w.signals.includes(v)) return false;
      if (v) w.signals[k] = v; else w.signals.splice(k, 1);
    }, k > 0 || w.signals.length > 1));
  } else out.push(signalField(t('signal'), w.signals[0], (v) => {
    w.signals = [v];
    for (const o of ['min', 'max', 'z1', 'z2']) delete w[o]; // the scale was for the other one
  }));
  if (kind.scale) {
    const set = (name) => (v) => { if (v === undefined) delete w[name]; else w[name] = v; };
    const names = kind.zones ? ['min', 'max', 'z1', 'z2'] : ['min', 'max'];
    out.push(el('div', { class: 'pair' }, ...names.map((n) => numberField(t(n), w[n], set(n)))));
    if (w.signals[0] === 'power') out.push(el('p', { class: 'note' }, t('kw')));
  }
  const own = el('input', { type: 'checkbox', checked: !!w.color });
  own.onchange = () => change(() => { if (own.checked) w.color = 'ffb347'; else delete w.color; });
  out.push(el('label', { class: 'check' }, own, t('ownColor')));
  if (w.color) {
    const color = el('input', { type: 'color', value: '#' + w.color, 'aria-label': t('color') });
    color.onchange = () => change(() => { w.color = color.value.slice(1); });
    out.push(color);
  }
  const cells = (name, label, least, most) => numberField(t(label), w[name], (v) => {
    const next = { x: w.x, y: w.y, w: w.w, h: w.h, [name]: Math.round(v ?? w[name]) };
    if (!M.fits(page(), next, w.kind, w)) return false;
    Object.assign(w, next);
  }, { min: least, max: most, step: 1 });
  out.push(el('div', { class: 'pair' }, cells('x', 'position', 0, M.COLS - 1), cells('y', 'row', 0, M.ROWS - 1),
    cells('w', 'width', kind.min[0], M.COLS), cells('h', 'height', kind.min[1], M.ROWS)));
  out.push(el('button', { type: 'button', onclick: () => removeWidget(picked) }, t('remove')));
  return out;
}
function listFields(l) {
  const swap = (i, by) => change(() => { l.values.splice(i + by, 0, ...l.values.splice(i, 1)); });
  const out = [el('h2', {}, t('lists')), textField(t('name'), l.title, M.listTitle, (v) => { if (!v.trim()) return false; l.title = v; }), el('p', { class: 'note' }, t('listNote')), el('h3', {}, t('values'))];
  l.values.forEach((v, i) => {
    const name = signalName(v), button = (label, text, disabled, onclick) => el('button', { type: 'button', title: t(label), 'aria-label': `${t(label)}: ${name}`, disabled, onclick }, text);
    out.push(el('div', { class: 'item' }, el('button', { type: 'button', disabled: true, title: name }, name),
      button('up', '↑', !i, () => swap(i, -1)), button('down', '↓', i === l.values.length - 1, () => swap(i, 1)),
      button('remove', '×', false, () => change(() => { l.values.splice(i, 1); }))));
  });
  if (l.values.length < M.MAX_VALUES) {
    const select = el('select', { 'aria-label': t('addValue') }, el('option', { value: '' }, t('addValue')),
      ...live.signals.filter((s) => !l.values.includes(s)).map((s) => el('option', { value: s }, signalName(s) + (has(s) ? '' : ` · ${t('missingTag')}`))));
    select.onchange = () => change(() => { l.values.push(select.value); });
    out.push(field('', select));
  }
  return out;
}
function properties() {
  const p = page(), l = list();
  $('properties').replaceChildren(...(l ? listFields(l)
    : !p ? [el('p', { class: 'note' }, t('noPages'))]
      : p.stock ? [el('h2', {}, t('s_' + p.stock)), el('p', { class: 'note' }, t('stockNote'))]
        : [el('h2', {}, t('pages')), textField(t('name'), p.title, M.asciiTitle, (v) => { if (!v.trim()) return false; p.title = v; }),
          ...(p.widgets[picked] ? widgetFields(p.widgets[picked]) : [el('p', { class: 'note' }, t(p.widgets.length ? 'pick' : 'emptyPage'))])]));
}

function render() {
  const all = current.type === 'page' ? model.pages : model.lists;
  if (current.index >= all.length) current = all.length ? { type: current.type, index: all.length - 1 } : { type: 'page', index: 0 };
  for (const e of document.querySelectorAll('[data-i18n]')) e.textContent = t(e.dataset.i18n);
  for (const e of document.querySelectorAll('[data-i18n-label]')) e.setAttribute('aria-label', t(e.dataset.i18nLabel));
  document.documentElement.lang = lang; document.title = `${t('title')} - BMW CIC Live Monitor`;
  $('canvas').setAttribute('aria-label', t('canvas'));
  $('language').textContent = t('language');
  $('undo').disabled = !past.length; $('redo').disabled = !future.length;
  $('template').replaceChildren(el('option', { value: '' }, t('template')), ...['empty', ...Object.keys(TEMPLATES)].map((k) => el('option', { value: k }, t('t_' + k))));
  $('engine').options[0].textContent = t('anyEngine');
  outline(); stage(); properties();
}

/* ---- Files ---- */
function download() {
  const name = (o) => o.title;
  const hollow = model.pages.find((p) => !p.stock && !p.widgets.length), bare = model.lists.find((l) => !l.values.length);
  const text = M.write(model);
  if (!model.pages.length && !model.lists.length && !Object.keys(model.alerts).length) return say(t('nothing'), true);
  if (hollow || bare) return say(`${t('problem')} ${hollow ? t('p_empty', { name: name(hollow) }) : t('l_empty', { name: name(bare) })}.`, true);
  const error = live.load(text);
  loaded = '';
  if (error) { say(`${t('problem')} ${reason(error)} (${text.split('\n')[error.line - 1]}).`, true); return; }
  const a = el('a', { href: URL.createObjectURL(new Blob([zip(USB, new TextEncoder().encode(text))], { type: 'application/zip' })), download: 'live-screens.zip' });
  a.click(); setTimeout(() => URL.revokeObjectURL(a.href), 1000);
  say(t('downloaded'));
}
async function openFile(file) {
  const text = await file.text(), error = live.load(text);
  loaded = '';
  if (error) say(`${t('bad')} ${file.name}: ${t('line')} ${error.line}, ${reason(error)}.`, true);
  else replace(M.parse(text), t('opened'));
}

async function start() {
  startLanguage();
  try {
    [live, engines] = await Promise.all([openPreview(), fetch('editor/engines.json').then((r) => r.json())]);
  } catch (e) { say(t('noPreview'), true); throw e; }
  $('engine').append(el('option', { value: '' }), ...Object.keys(engines).map((k) => el('option', { value: k }, k)));
  for (const kind of Object.keys(M.KINDS)) $('add-widgets').append(el('button', { type: 'button', 'data-kind': kind, 'data-i18n': kind, onclick: () => addWidget(kind) }));
  $('language').onclick = () => { setLanguage(lang === 'es' ? 'en' : 'es'); live.language(lang); say(''); render(); };
  $('undo').onclick = () => step(past, future);
  $('redo').onclick = () => step(future, past);
  $('download').onclick = download;
  $('file').onchange = async () => { const f = $('file').files[0]; $('file').value = ''; if (f) await openFile(f); };
  $('template').onchange = () => { const k = $('template').value; if (k) replace(k === 'empty' ? M.empty() : M.parse(TEMPLATES[k])); };
  $('add-page').onclick = () => change(() => {
    model.pages.push({ title: `${t('newPage')} ${model.pages.length + 1}`, widgets: [] }); current = { type: 'page', index: model.pages.length - 1 }; picked = -1;
  });
  $('add-stock').onchange = () => change(() => { model.pages.push({ stock: $('add-stock').value }); current = { type: 'page', index: model.pages.length - 1 }; picked = -1; });
  $('add-list').onclick = () => change(() => { model.lists.push({ title: `${t('newList')} ${model.lists.length + 1}`, values: [] }); current = { type: 'list', index: model.lists.length - 1 }; });
  $('engine').onchange = () => { useEngine(); render(); };
  $('screen').onchange = () => { width = Number($('screen').value); $('canvas').width = width; live.open(width); render(); };
  $('play').onclick = () => { playing = !playing; last = 0; if (playing) requestAnimationFrame(tick); stage(); };
  document.addEventListener('keydown', (e) => {
    if (!(e.ctrlKey || e.metaKey) || e.target.matches('input')) return;
    const k = e.key.toLowerCase();
    if (k === 'z' && !e.shiftKey) { e.preventDefault(); step(past, future); } else if (k === 'y' || k === 'z') { e.preventDefault(); step(future, past); }
  });
  model = M.parse(TEMPLATES.sport);
  try {
    const saved = JSON.parse(localStorage.getItem(KEY)), text = saved && M.write(saved);
    if (saved && M.write(M.parse(text)) === text) model = saved;
  } catch { /* nothing kept, or from another version */ }
  live.language(lang); useEngine(); render();
}
start();
