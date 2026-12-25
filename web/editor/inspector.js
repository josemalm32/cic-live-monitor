// What can be changed of the page, list or element in use.
import { $, el } from '../analyzer/dom.js';
import { S, t, change, page, list, own, picked, has, nameOf, widgetName, stockName, setSignal, removeWidget, addPage, move, hooks } from './state.js';
import { GROUPS, CATALOG, COLORS } from './catalog.js';
import { icon } from './icons.js';
import * as M from './model.js';

const field = (label, input, note) => el('label', { class: 'field' }, el('span', {}, label), input, note ? el('small', {}, note) : null);
const button = (sign, label, onclick, props = {}) => el('button', { type: 'button', onclick, 'data-f': label, ...props }, icon(sign), label);

/** Takes effect while typing; what cannot be used goes back to what it was on leaving. */
function textField(label, note, value, clean, set, name) {
  const input = el('input', { type: 'text', value, 'data-f': name, autocomplete: 'off' });
  input.oninput = () => { const v = clean(input.value); if (v.trim()) { value = v; change(() => set(v), name); } };
  input.onblur = () => { input.value = value; };
  return field(label, input, note);
}
function numberInput(label, value, set, name, props = {}) {
  const input = el('input', { type: 'number', step: 'any', value, 'data-f': name, ...props });
  input.oninput = () => { if (Number.isFinite(input.valueAsNumber)) set(input.valueAsNumber); };
  return field(label, input);
}
function signalSelect(label, value, others, set, optional) {
  const option = (k) => el('option', { value: k, selected: k === value, disabled: others.includes(k) }, nameOf(k));
  const select = el('select', { 'data-f': label }, optional ? el('option', { value: '' }, t('none')) : null,
    ...GROUPS.map((g) => [g, g.keys.filter((k) => has(k) || k === value)]).filter(([, keys]) => keys.length).map(([g, keys]) => el('optgroup', { label: t('g_' + g.id) }, ...keys.map(option))));
  select.onchange = () => change(() => set(select.value));
  return field(label, select);
}

function look(w) {
  let blocked = false;
  return el('div', { class: 'field' }, el('span', {}, t('look')), el('div', { class: 'looks', role: 'group', 'aria-label': t('look') },
    ...['gauge', 'number', 'bar', 'chart'].concat(w.signals[0] === 'rpm' ? ['shift'] : []).map((kind) => {
      const next = M.convert(own().widgets, S.picked, kind);
      blocked ||= !next;
      const why = next ? '' : kind === 'chart' && own().widgets.some((o) => o.kind === 'chart') ? t('one_chart') : t('noRoom');
      return el('button', { type: 'button', 'aria-pressed': String(kind === w.kind), disabled: !next, title: why, 'data-f': `look-${kind}`, onclick: () => change(() => { own().widgets = M.convert(own().widgets, S.picked, kind); }) }, icon(kind), t(kind));
    })), blocked ? el('small', {}, t('greyed')) : null);
}
function colours(w) {
  const set = (c) => () => change(() => { if (c) w.color = c; else delete w.color; });
  const swatch = (c) => { const b = el('button', { type: 'button', class: 'swatch', 'aria-label': '#' + c, 'aria-pressed': String(w.color === c), 'data-f': `color-${c}`, onclick: set(c) }); b.style.background = '#' + c; return b; };
  const other = el('input', { type: 'color', value: '#' + (w.color ?? '1c69d4'), 'aria-label': t('otherColor'), title: t('otherColor'), 'data-f': 'color-other' });
  other.onchange = () => set(other.value.slice(1))();
  return el('div', { class: 'field' }, el('span', {}, t('color')), el('div', { class: 'swatches', role: 'group', 'aria-label': t('color') },
    el('button', { type: 'button', class: 'auto', 'aria-pressed': String(!w.color), 'data-f': 'color-auto', onclick: set('') }, t('auto')), ...COLORS.map(swatch), other));
}
function scale(w) {
  const { zones } = M.KINDS[w.kind], usual = CATALOG[w.signals[0]].scale, ranged = w.max !== undefined, zoned = w.z1 !== undefined;
  const flag = (label, checked, onchange, name) => { const c = el('input', { type: 'checkbox', checked, 'data-f': name }); c.onchange = () => change(() => onchange(c.checked)); return el('label', { class: 'check' }, c, label); };
  const bad = el('p', { class: 'bad', hidden: true, role: 'alert' }, t('badScale'));
  const typed = { min: w.min ?? 0, max: w.max, z1: w.z1, z2: w.z2 };
  const input = (name, label) => numberInput(t(label), typed[name], (v) => {
    typed[name] = v; bad.hidden = M.goodScale(typed);
    if (bad.hidden) change(() => { for (const k in typed) if (typed[k] !== undefined) w[k] = typed[k]; }, 'scale');
  }, `scale-${name}`);
  return [
    flag(t('ownScale'), ranged, (on) => { if (on) [w.min, w.max] = usual; else for (const k of ['min', 'max', 'z1', 'z2']) delete w[k]; }, 'own-scale'),
    ranged ? el('div', { class: 'pair' }, input('min', 'from'), input('max', 'to')) : null,
    bad,
    ranged && zones ? flag(t('zones'), zoned, (on) => {
      if (!on) { delete w.z1; delete w.z2; return; }
      const min = w.min ?? 0, part = (n) => Number((min + (w.max - min) * n).toFixed(2)), fit = usual[2] >= min && usual[3] <= w.max;
      w.min = min; w.z1 = fit ? usual[2] : part(0.65); w.z2 = fit ? usual[3] : part(0.85);
    }, 'zones') : null,
    ranged && zoned ? el('div', { class: 'pair' }, input('z1', 'z1'), input('z2', 'z2')) : null,
    ranged && w.signals[0] === 'power' ? el('p', { class: 'note' }, t('kw')) : null,
  ];
}
let exactOpen = false;
function exact(w) {
  const { min } = M.KINDS[w.kind];
  const input = (name, least, most) => numberInput(t(name), w[name], (v) => {
    const all = M.arrange(own().widgets, S.picked, { x: w.x, y: w.y, w: w.w, h: w.h, [name]: Math.round(v) });
    if (all) { change(() => { all.forEach((o, i) => Object.assign(own().widgets[i], o)); }, `exact-${name}`); }
  }, `exact-${name}`, { min: least, max: most, step: 1 });
  const d = el('details', { open: exactOpen }, el('summary', {}, t('exact')), el('div', { class: 'pair' }, input('x', 0, M.COLS - 1), input('y', 0, M.ROWS - 1), input('w', min[0], M.COLS), input('h', min[1], M.ROWS)), el('p', { class: 'note' }, t('keys')));
  d.ontoggle = () => { exactOpen = d.open; };
  return d;
}
function widget(w) {
  const lost = (w.signals ?? []).filter((s) => !has(s)), out = [];
  if (w.kind === 'text') out.push(textField(t('words'), t('wordsNote'), w.text, M.asciiTitle, (v) => { w.text = v; }, 'words'));
  else if (w.kind === 'chart') {
    w.signals.forEach((s, k) => out.push(signalSelect(t('line', { n: k + 1 }), s, w.signals.filter((o) => o !== s), (v) => { if (v) w.signals[k] = v; else w.signals.splice(k, 1); }, w.signals.length > 1)));
    const free = Object.keys(CATALOG).find((k) => has(k) && !w.signals.includes(k));
    if (w.signals.length < 3 && free) out.push(button('plus', t('addLine'), () => change(() => { w.signals.push(free); })));
  } else out.push(signalSelect(t('shows'), w.signals[0], [], (v) => setSignal(w, v)));
  if (lost.length) out.push(el('p', { class: 'warn' }, icon('warn'), t('missingHere')));
  if (w.kind !== 'text') out.push(look(w));
  out.push(colours(w));
  if (M.KINDS[w.kind].scale) out.push(...scale(w));
  const copy = M.place(own(), w.kind), i = S.picked;
  out.push(exact(w), el('div', { class: 'actions' },
    button('copy', t('duplicate'), () => change(() => { own().widgets.push({ ...M.copy(w), ...copy }); S.picked = own().widgets.length - 1; }), { disabled: !copy, title: copy ? '' : t('noRoom') }),
    button('trash', t('remove'), () => removeWidget(i))));
  return [el('header', {}, el('div', {}, el('p', { class: 'kind' }, t(w.kind)), el('h2', {}, widgetName(w))), el('button', { type: 'button', class: 'quiet', title: t('done'), 'aria-label': t('done'), onclick: () => { S.picked = -1; hooks.render(); } }, icon('close'))), ...out];
}

function whole(all, index, title, type) {
  const go = (by) => () => { S.at[S.mode] = index + by; change(() => move(all, index, index + by)); };
  return [
    el('div', { class: 'actions' }, button('left', t('earlier'), go(-1), { disabled: !index }), button('right', t('later'), go(1), { disabled: index === all.length - 1 })),
    el('div', { class: 'actions' },
      title ? button('copy', t('duplicate'), type === 'page' ? () => addPage({ ...M.copy(all[index]), title: M.asciiTitle(`${title} 2`) })
        : () => change(() => { all.splice(index + 1, 0, { ...M.copy(all[index]), title: M.listTitle(`${title} 2`) }); S.at.lists++; }), { disabled: all.length >= (type === 'page' ? M.MAX_PAGES : M.MAX_LISTS) }) : null,
      button('trash', t(type === 'page' ? 'removePage' : 'removeList'), () => change(() => { all.splice(index, 1); }))),
  ];
}
export function inspector() {
  const p = page(), l = list(), w = picked(), side = $('inspector');
  side.hidden = !p && !l;
  side.classList.toggle('editing', !!w);
  if (side.hidden) return;
  const title = (text) => el('header', {}, el('h2', {}, text));
  if (w) side.replaceChildren(...widget(w).filter(Boolean));
  else if (l) side.replaceChildren(title(t('list')), textField(t('name'), '', l.title, M.listTitle, (v) => { l.title = v; }, 'list-name'), ...whole(S.model.lists, S.at.lists, l.title, 'list'));
  else if (p.stock) side.replaceChildren(title(stockName(p.stock)), el('p', { class: 'note' }, t('stockNote')), ...whole(S.model.pages, S.at.pages, '', 'page'));
  else {
    const lost = [...new Set(p.widgets.flatMap((o) => o.signals ?? []))].filter((s) => !has(s));
    side.replaceChildren(title(t('page')), textField(t('name'), t('nameNote'), p.title, M.asciiTitle, (v) => { p.title = v; }, 'page-name'), ...whole(S.model.pages, S.at.pages, p.title, 'page'),
      ...(lost.length ? [el('p', { class: 'warn' }, icon('warn'), t('missing', { list: lost.map(nameOf).join(', ') }))] : []),
      el('div', { class: 'tips' }, el('h3', {}, t('tips')), el('ul', {}, ...['tip1', 'tip2', 'tip3', 'tip4'].map((k) => el('li', {}, t(k))))));
  }
}

/* ---- Alerts ---- */
const LIMITS = { coolant: [80, 130, 1, 110, '°C'], oil: [90, 160, 1, 130, '°C'], boost: [0.5, 4, 0.1, 2.5, 'bar'] };
export function alerts() {
  $('alerts').hidden = S.mode !== 'alerts';
  if ($('alerts').hidden) return;
  $('alerts').replaceChildren(...Object.entries(LIMITS).filter(([k]) => has(k) || S.model.alerts[k] !== undefined).map(([k, [min, max, step, usual, unit]]) => {
    const v = S.model.alerts[k], state = v === undefined ? 'alertKeep' : v > 0 ? 'alertOn' : 'alertOff', show = (n) => `${n} ${unit}`;
    const set = { alertKeep: () => { delete S.model.alerts[k]; }, alertOn: () => { S.model.alerts[k] = v > 0 ? v : usual; }, alertOff: () => { S.model.alerts[k] = 0; } };
    const out = el('output', {}, show(v)), range = el('input', { type: 'range', min: Math.min(min, v || min), max: Math.max(max, v || max), step, 'data-f': `limit-${k}`, 'aria-label': `${t('a_' + k)}: ${t('aboveOf')}` });
    range.value = v;
    range.oninput = () => { out.textContent = show(range.valueAsNumber); change(() => { S.model.alerts[k] = range.valueAsNumber; }, `limit-${k}`); };
    return el('section', { class: 'alert' }, el('h2', {}, t('a_' + k)),
      el('div', { class: 'segments', role: 'group', 'aria-label': t('a_' + k) }, ...Object.keys(set).map((s) => el('button', { type: 'button', 'aria-pressed': String(s === state), 'data-f': `${s}-${k}`, onclick: () => change(set[s]) }, t(s)))),
      state === 'alertOn' ? el('div', { class: 'limit' }, el('p', {}, t('aboveOf'), ' ', out), range) : el('p', { class: 'note' }, t(state === 'alertKeep' ? 'keepNote' : 'offNote')));
  }));
}
