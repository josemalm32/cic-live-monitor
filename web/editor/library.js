// The values that the engine gives, ready to be put on the screen.
import { $, el } from '../analyzer/dom.js';
import { S, t, say, change, page, list, own, has, doubtful, nameOf, unitOf, noteOf, kindOf, addPage, addList, addWidget } from './state.js';
import { CATALOG, GROUPS } from './catalog.js';
import { icon } from './icons.js';
import { hover, clearHover, dropValue } from './stage.js';
import * as M from './model.js';

const plain = (s) => s.normalize('NFD').replace(/[\u0300-\u036f]/g, '').toLowerCase();
const matches = (key, words) => plain(Object.values(CATALOG[key]).filter((v) => typeof v === 'string').join(' ') + ' ' + key).includes(words);

let dragged = false;
function put(key) {
  if (dragged) return;
  // The first value makes the page or the list it goes on.
  if (S.mode === 'pages' && !page()) addPage({ title: `${t('newPage')} 1`, widgets: [] });
  if (S.mode === 'lists' && !list()) addList();
  if (S.mode === 'pages') { addWidget(kindOf(key), key); return; }
  if (list().values.length >= M.MAX_VALUES) { say(t('tooMany', { n: M.MAX_VALUES }), true); return; }
  change(() => { const v = list().values, at = v.indexOf(key); if (at < 0) v.push(key); else v.splice(at, 1); });
}
/** Dragging starts after a few pixels, so that a click is still a click. With a finger the list scrolls instead. */
function grab(e, key) {
  if (e.button || e.pointerType === 'touch' || e.currentTarget.disabled) return;
  const x = e.clientX, y = e.clientY;
  let ghost;
  const move = (m) => {
    if (!ghost && Math.hypot(m.clientX - x, m.clientY - y) < 6) return;
    if (!ghost) { ghost = el('div', { id: 'carried' }, icon(kindOf(key)), nameOf(key)); document.body.append(ghost); document.body.classList.add('carrying'); }
    ghost.style.transform = `translate(${m.clientX + 12}px, ${m.clientY + 12}px)`;
    hover(key, m.clientX, m.clientY);
  };
  const end = (u) => {
    removeEventListener('pointermove', move); removeEventListener('pointerup', end); removeEventListener('pointercancel', end); removeEventListener('keydown', stop);
    if (!ghost) return;
    ghost.remove(); document.body.classList.remove('carrying');
    dragged = true; setTimeout(() => { dragged = false; }, 0); // the click that comes after letting go
    if (u.type === 'pointerup') dropValue(key); else clearHover();
  };
  const stop = (k) => { if (k.key === 'Escape') end({ type: 'cancel' }); };
  addEventListener('pointermove', move); addEventListener('pointerup', end); addEventListener('pointercancel', end); addEventListener('keydown', stop);
}
export function library() {
  $('library').hidden = S.mode === 'alerts';
  if ($('library').hidden) return;
  const p = own(), l = list(), ready = !page()?.stock, words = plain($('search').value.trim());
  $('hint').textContent = t(S.target ? 'hint_target' : S.mode === 'lists' ? 'hint_lists' : ready ? 'hint_pages' : 'hint_stock');
  $('hint').classList.toggle('aim', !!S.target);
  const used = new Set(l ? l.values : p?.widgets.flatMap((w) => w.signals ?? []));
  const groups = GROUPS.map((g) => [g.id, g.keys.filter((k) => has(k) && (!words || matches(k, words)))]).filter(([, keys]) => keys.length);
  $('values').replaceChildren(...groups.map(([id, keys]) => el('section', {}, el('h3', {}, t('g_' + id)), ...keys.map((key) => {
    const on = used.has(key), maybe = doubtful(key), note = [noteOf(key), maybe ? t('maybeNote') : ''].filter(Boolean).join('. ');
    const b = el('button', { type: 'button', class: 'signal' + (on ? ' used' : ''), disabled: !ready, title: note, 'data-f': `signal-${key}`, ...(l ? { 'aria-pressed': String(on) } : {}), onclick: () => put(key) },
      icon(kindOf(key)), el('span', { class: 'signal-name' }, nameOf(key), maybe ? el('small', {}, t('maybe')) : null), el('span', { class: 'unit' }, unitOf(key)),
      on ? el('span', { class: 'on', title: t('inUse') }, icon('check')) : null);
    b.onpointerdown = (e) => grab(e, key);
    return b;
  }))), ...(groups.length ? [] : [el('p', { class: 'note' }, t('noMatch'))]));
  $('extras').hidden = !p;
  if (p) $('extras').replaceChildren(el('h3', {}, t('others')), el('div', { class: 'extras' }, ...['chart', 'shift', 'text'].map((kind) => {
    const first = kind === 'chart' ? ['boost', 'coolant', 'rpm'].find(has) ?? S.live.signals.find(has) : 'rpm';
    const full = p.widgets.filter((w) => w.kind === kind).length >= M.KINDS[kind].most, blocked = full && kind !== 'text' ? t('one_' + kind) : !M.place(p, kind) && !M.makeRoom(p, kind) ? t('noRoom') : '';
    return el('button', { type: 'button', disabled: !!blocked, 'data-f': `extra-${kind}`, onclick: () => addWidget(kind, first) }, icon(kind), el('span', {}, t(kind), blocked ? el('small', {}, blocked) : null));
  })));
}
