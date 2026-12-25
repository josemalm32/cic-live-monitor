// The screen of the car in the middle, with what can be grabbed on top of it, and the pages below.
import { $, el } from '../analyzer/dom.js';
import { S, t, say, reason, change, commit, hooks, page, list, own, picked, open, has, nameOf, labelOf, sampleOf, kindOf, stockName, widgetName, setSignal, addWidget, removeWidget, addList, move } from './state.js';
import { icon } from './icons.js';
import { thumb, hasChart } from './thumbs.js';
import * as M from './model.js';

let clock = 40000, loaded = '', charted = '', cell = null;

/* ---- Picture ---- */
/** The pages that have something: the app takes no empty ones. */
const drawable = () => S.model.pages.filter((p) => p.stock || p.widgets.length);
export function draw(force) {
  if (!S.live || S.mode !== 'pages') return;
  const pages = drawable(), p = page(), at = pages.indexOf(p), context = $('canvas').getContext('2d');
  if (at < 0) { context.fillStyle = '#000'; context.fillRect(0, 0, S.width, 480); return; }
  const text = M.write({ alerts: {}, lists: [], pages });
  if (text !== loaded) {
    const error = S.live.load(text);
    if (error) { say(reason(error), true); return; }
    loaded = text;
  }
  S.live.drive(clock);
  const number = p.stock ? M.STOCK.indexOf(p.stock) : 5 + at;
  const chart = hasChart(p) ? `${S.car} ${p.stock ?? p.widgets.find((w) => w.kind === 'chart').signals}` : '';
  if (chart !== charted) {
    charted = chart;
    if (chart) clock = S.live.past(number, clock);
  }
  S.live.draw(context, number, clock, force);
}
export const forget = () => { loaded = ''; }; // another file has been given to the app
export function useCar() {
  S.live.engine(S.signals ? [...S.signals.any] : S.live.signals.keys(), !S.signals || S.signals.diesel);
  charted = '';
}
export function useWidth() { $('canvas').width = S.width; S.live.open(S.width); }
let last = 0, running = false;
export function play() {
  if (running || !S.playing) return;
  running = true; last = 0;
  requestAnimationFrame(function tick(now) {
    running = S.playing;
    if (!running) return;
    requestAnimationFrame(tick);
    if (now - last < 66) return;
    clock += last ? Math.min(now - last, 500) : 66; last = now;
    draw();
  });
}

/* ---- Elements ---- */
const pct = (v, of) => `${v / of * 100}%`;
function locate(e, b) { Object.assign(e.style, { left: pct(b.x, M.COLS), top: pct(b.y, M.ROWS), width: pct(b.w, M.COLS), height: pct(b.h, M.ROWS) }); }
const boxes = () => [...$('grid').querySelectorAll('.box')];
const EDGES = ['n', 's', 'w', 'e', 'nw', 'ne', 'sw', 'se'];

function grid() {
  const p = own(), g = S.live.grid, view = $('grid');
  Object.assign(view.style, { left: pct(g.left, S.width), top: pct(g.top, 480), width: pct(g.cellWidth * M.COLS, S.width), height: pct(g.cellHeight * M.ROWS, 480) });
  view.hidden = !p;
  view.classList.toggle('aiming', !!S.target);
  view.replaceChildren(...(p ? p.widgets : []).map((w, i) => {
    const on = i === S.picked, name = `${t(w.kind)}: ${widgetName(w)}`;
    const box = el('div', { class: 'box' + (on ? ' picked' : ''), role: 'button', tabIndex: 0, 'aria-label': name, 'aria-pressed': String(on), 'data-f': `box${i}`, title: on ? '' : name },
      ...(on ? EDGES.map((d) => el('span', { class: `edge ${d}`, 'data-edge': d })) : []));
    locate(box, w);
    box.onpointerdown = (e) => drag(e, box, i);
    box.onkeydown = (e) => keys(e, w, i);
    return box;
  }));
  const w = picked();
  if (w) {
    const x = el('button', { type: 'button', class: 'box-remove', title: t('removeThis', { name: widgetName(w) }), 'aria-label': t('removeThis', { name: widgetName(w) }), onclick: () => removeWidget(S.picked) }, icon('close'));
    Object.assign(x.style, { left: pct(w.x + w.w, M.COLS), top: pct(w.y, M.ROWS) });
    view.append(x);
  }
  cell = el('div', { class: 'cell', hidden: true }, icon('plus'));
  view.append(cell);
  if (S.target) mark(S.target);
}
function mark(at) { locate(cell, { ...at, w: 1, h: 1 }); cell.hidden = false; cell.classList.toggle('target', at === S.target); }
/** The cell under the pointer, or null if it is outside or taken. */
function cellAt(x, y) {
  const r = $('grid').getBoundingClientRect(), at = { x: Math.floor((x - r.left) / r.width * M.COLS), y: Math.floor((y - r.top) / r.height * M.ROWS), w: 1, h: 1 };
  return at.x < 0 || at.y < 0 || at.x >= M.COLS || at.y >= M.ROWS ? null : { x: at.x, y: at.y, index: own().widgets.findIndex((w) => M.overlap(w, at)) };
}

function drag(e, box, i) {
  if (e.button) return;
  e.preventDefault();
  const p = own(), before = M.copy(S.model), start = p.widgets.map((w) => ({ ...w })), first = start[i];
  const edge = e.target.dataset.edge ?? '', area = $('grid').getBoundingClientRect(), from = { x: e.clientX, y: e.clientY };
  let seen = '0,0', moved = false;
  box.setPointerCapture(e.pointerId);
  const all = boxes();
  box.onpointermove = (m) => {
    const dx = Math.round((m.clientX - from.x) / area.width * M.COLS), dy = Math.round((m.clientY - from.y) / area.height * M.ROWS);
    if (`${dx},${dy}` === seen) return;
    seen = `${dx},${dy}`;
    if (!moved) { moved = true; $('grid').classList.add('moving'); $('grid').querySelector('.box-remove')?.remove(); box.classList.add('grabbed'); }
    let { x, y, w, h } = first;
    if (!edge) { x = clamp(x + dx, 0, M.COLS - w); y = clamp(y + dy, 0, M.ROWS - h); } else {
      const [least, low] = M.KINDS[first.kind].min;
      if (edge.includes('e')) w = clamp(w + dx, least, M.COLS - x);
      if (edge.includes('s')) h = clamp(h + dy, low, M.ROWS - y);
      if (edge.includes('w')) { const d = clamp(dx, -x, w - least); x += d; w -= d; }
      if (edge.includes('n')) { const d = clamp(dy, -y, h - low); y += d; h -= d; }
    }
    const next = M.arrange(start, i, { x, y, w, h });
    box.classList.toggle('bad', !next);
    if (!next) return;
    p.widgets = next; next.forEach((o, k) => locate(all[k], o)); draw(true);
  };
  const end = (u) => {
    box.onpointermove = box.onpointerup = box.onpointercancel = null;
    $('grid').classList.remove('moving');
    S.picked = i; S.target = null;
    if (u.type === 'pointerup') { if (moved) commit(before); } else S.model = before;
    hooks.render();
    boxes()[i]?.focus({ preventScroll: true });
  };
  box.onpointerup = box.onpointercancel = end;
}
const clamp = (v, least, most) => Math.max(least, Math.min(most, v));
/** Also for the element selected while the focus is somewhere else. */
export function keys(e, w, i) {
  const by = { ArrowLeft: [-1, 0], ArrowRight: [1, 0], ArrowUp: [0, -1], ArrowDown: [0, 1] }[e.key];
  if (by) {
    e.preventDefault();
    const next = e.shiftKey ? { x: w.x, y: w.y, w: w.w + by[0], h: w.h + by[1] } : { x: w.x + by[0], y: w.y + by[1], w: w.w, h: w.h };
    const all = M.arrange(own().widgets, i, next);
    S.picked = i;
    if (all) change(() => { own().widgets = all; }); else hooks.render();
  } else if (e.key === 'Enter' || e.key === ' ') { e.preventDefault(); S.picked = i; hooks.render(); }
  else if (e.key === 'Delete' || e.key === 'Backspace') { e.preventDefault(); removeWidget(i); }
}

/* ---- A value dragged from the library ---- */
let drop = null;
/** Shows what happens if the value is let go here, and remembers it. */
export function hover(key, x, y) {
  clearHover();
  if (S.mode === 'lists') {
    const r = $('bmw').getBoundingClientRect();
    if (list() && x > r.left && x < r.right && y > r.top && y < r.bottom && !list().values.includes(key)) { drop = { list: true }; $('bmw').classList.add('over'); }
    return;
  }
  const at = own() && cellAt(x, y);
  if (!at) return;
  if (at.index >= 0) {
    if (own().widgets[at.index].kind === 'text') return;
    drop = { index: at.index }; const box = boxes()[at.index];
    box.classList.add('over'); box.dataset.say = t('dropReplace', { name: nameOf(key) });
    return;
  }
  for (const kind of new Set([kindOf(key), 'number'])) {
    const box = M.placeAt(own(), kind, at);
    if (!box) continue;
    drop = { cell: at, kind };
    const ghost = el('div', { class: 'ghost' }, t('dropAdd')); locate(ghost, box); $('grid').append(ghost);
    return;
  }
}
export function clearHover() {
  drop = null; $('bmw').classList.remove('over'); $('grid').querySelector('.ghost')?.remove();
  for (const b of boxes()) b.classList.remove('over');
}
export function dropValue(key) {
  const to = drop; clearHover();
  if (!to) return;
  if (to.list) change(() => { if (list().values.length >= M.MAX_VALUES) return false; list().values.push(key); });
  else if (to.cell) { S.target = to.cell; addWidget(to.kind, key); S.target = null; hooks.render(); }
  else change(() => { const w = own().widgets[to.index]; S.picked = to.index; if (w.kind !== 'chart') setSignal(w, key); else if (!w.signals.includes(key)) { if (w.signals.length === 3) w.signals.pop(); w.signals.push(key); } });
}

/* ---- BMW list ---- */
function bmw() {
  const l = list();
  $('bmw').hidden = !l;
  if (!l) return;
  const swap = (i, to) => change(() => move(l.values, i, to));
  $('bmw').replaceChildren(el('h2', {}, l.title), el('ol', {}, ...l.values.map((v, i) => {
    const name = labelOf(v), button = (what, sign, disabled, onclick) => el('button', { type: 'button', class: 'quiet', title: t(what), 'aria-label': `${t(what)}: ${name}`, 'data-f': `${what}${v}`, disabled, onclick }, icon(sign));
    const row = el('li', { draggable: true }, el('span', { class: 'what' }, name), el('span', { class: 'value' }, has(v) ? sampleOf(v) : '--'),
      button('up', 'up', !i, () => swap(i, i - 1)), button('down', 'down', i === l.values.length - 1, () => swap(i, i + 1)), button('remove', 'close', false, () => change(() => { l.values.splice(i, 1); })));
    sortable(row, 'value', i, swap);
    return row;
  })), ...(l.values.length ? [] : [el('p', { class: 'note' }, t('emptyList'))]));
}
/** Rows and cards that change places with the mouse; the buttons do the same. */
function sortable(e, type, i, swap) {
  e.ondragstart = (d) => { d.dataTransfer.setData(`text/x-${type}`, String(i)); d.dataTransfer.effectAllowed = 'move'; };
  e.ondragover = (d) => { if (d.dataTransfer.types.includes(`text/x-${type}`)) { d.preventDefault(); e.classList.add('over'); } };
  e.ondragleave = () => e.classList.remove('over');
  e.ondrop = (d) => { d.preventDefault(); e.classList.remove('over'); const from = Number(d.dataTransfer.getData(`text/x-${type}`)); if (from !== i) swap(from, i); };
}

/* ---- Pages or lists, below ---- */
function strip(gallery) {
  const pages = S.mode === 'pages', all = S.model[S.mode] ?? [], most = pages ? M.MAX_PAGES : M.MAX_LISTS;
  $('strip').hidden = S.mode === 'alerts' || !all.length;
  if ($('strip').hidden) return;
  $('strip').setAttribute('aria-label', t(pages ? 'pagesOf' : 'listsOf'));
  $('strip').replaceChildren(...all.map((p, i) => {
    const name = p.stock ? stockName(p.stock) : p.title, on = i === S.at[S.mode];
    const canvas = pages ? el('canvas', { width: 320, height: 109 }) : null;
    if (pages) thumb(canvas, p);
    const card = el('button', { type: 'button', class: 'card', draggable: true, 'aria-current': String(on), 'data-f': `card${i}`, onclick: () => open(i) },
      canvas ?? el('span', { class: 'mini' }, ...(p.values.length ? p.values.slice(0, 4) : ['']).map((v) => el('span', {}, v && labelOf(v)))), el('span', { class: 'card-name' }, name || '—'));
    sortable(card, S.mode, i, (from, to) => { S.at[S.mode] = to; change(() => move(all, from, to)); });
    return card;
  }), el('button', { type: 'button', class: 'card add', disabled: all.length >= most, title: all.length >= most ? t('maxPages', { n: most }) : '', 'data-f': 'add', onclick: pages ? gallery : addList }, icon('plus'), el('span', {}, t(pages ? 'addPage' : 'addList'))),
  ...(pages ? [el('p', { class: 'note' }, t('settingsTab'))] : []));
}

/** The tabs of the picture open their page, as in the car. */
function tabs() {
  const pages = drawable().filter((p) => p.stock !== 'dpf' || ['soot', 'ash', 'egt_dpf', 'dpf_diff', 'ignition', 'lambda1'].some(has));
  $('tabs').replaceChildren(...pages.map((p) => el('button', { type: 'button', tabIndex: -1, 'aria-hidden': 'true', onclick: () => open(S.model.pages.indexOf(p)) })), el('span'));
}
export function stage(gallery) {
  const pages = S.mode === 'pages', p = page(), l = list();
  $('screen').hidden = !pages; $('view-tools').hidden = !pages; $('bmw').hidden = S.mode !== 'lists';
  $('blank').hidden = pages ? !!p && (!!p.stock || p.widgets.length > 0) : S.mode !== 'lists' || !!l;
  if (!$('blank').hidden) {
    const what = pages ? p ? 'emptyPage' : 'noPages' : 'noLists';
    $('blank').replaceChildren(el('h2', {}, t(what)), el('p', {}, t(what + 'Note')), el('button', { type: 'button', class: pages && p ? '' : 'primary', onclick: pages ? gallery : addList }, t(pages ? 'useDesign' : 'firstList')));
  }
  if (pages) { grid(); tabs(); draw(true); } else if (S.mode === 'lists') bmw();
  strip(gallery);
}
export function startStage() {
  const view = $('grid');
  view.onpointermove = (e) => {
    if (S.target || e.target !== view || e.pointerType === 'touch') { if (!S.target && e.target !== cell && !cell?.contains(e.target)) cell.hidden = true; return; }
    const at = cellAt(e.clientX, e.clientY);
    if (at && at.index < 0) mark(at); else cell.hidden = true;
  };
  view.onpointerleave = () => { if (!S.target && cell) cell.hidden = true; };
  view.onclick = (e) => {
    if (e.target !== view) return;
    const at = cellAt(e.clientX, e.clientY);
    S.picked = -1; S.target = at && at.index < 0 && !(S.target && S.target.x === at.x && S.target.y === at.y) ? at : null;
    hooks.render();
    if (S.target && matchMedia('(max-width: 999px)').matches) $('library').scrollIntoView({ behavior: 'smooth' });
  };
}
