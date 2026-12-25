// The windows on top of the editor: choosing the engine and a design, and taking the result to the car.
import { $, el } from '../analyzer/dom.js';
import { lang } from '../analyzer/i18n.js';
import { S, t, plural, say, reason, change, keepView, hooks, open, addPage, has, kindOf, stockName } from './state.js';
import { TEXT } from './i18n.js';
import { CARS, ANY, carSignals } from './cars.js';
import { DESIGNS, compose } from './designs.js';
import { icon } from './icons.js';
import { thumb } from './thumbs.js';
import { forget, useCar } from './stage.js';
import { canWrite, writeUsb, downloadZip } from './usb.js';
import * as M from './model.js';

const box = () => $('dialog'), close = () => box().close();
function show(title, note, ...parts) {
  box().replaceChildren(el('header', {}, el('div', {}, el('h2', {}, title), note ? el('p', { class: 'note' }, note) : null),
    el('button', { type: 'button', class: 'quiet', title: t('close'), 'aria-label': t('close'), onclick: close }, icon('close'))), ...parts.filter(Boolean));
  box().classList.toggle('narrow', title === t('carTitle'));
  if (!box().open) box().showModal();
}
export function setCar(id) { S.car = id; S.signals = id ? carSignals(id, S.engines) : null; useCar(); keepView(); hooks.render(); }

/* ---- Engine ---- */
let fuel = '';
function engines(again) {
  const now = fuel || (S.signals ? CARS.find((c) => c.id === S.car)?.fuel ?? S.car : 'diesel');
  const pick = (id) => { const y = box().scrollTop; setCar(id); again(); box().scrollTop = y; box().querySelector('.engine[aria-pressed=true]')?.focus({ preventScroll: true }); };
  const card = (id, name, line, models) => el('button', { type: 'button', class: 'engine', 'aria-pressed': String(S.car === id), onclick: () => pick(id) }, el('b', {}, name), el('span', {}, line), models ? el('small', {}, models) : null);
  return el('div', {}, el('div', { class: 'segments', role: 'group' }, ...['diesel', 'petrol', 'electric'].map((f) => el('button', { type: 'button', 'aria-pressed': String(now === f), onclick: () => { fuel = f; if (ANY.includes(f)) pick(f); else pick(CARS.find((c) => c.fuel === f).id); } }, t(f)))),
    el('div', { class: 'engines' }, ...CARS.filter((c) => c.fuel === now).map((c) => card(c.id, c.id, c[lang], c.models)), ANY.includes(now) ? card(now, t('unsure'), t('unsureNote')) : null));
}
export function chooseCar() { fuel = ''; const again = () => show(t('step1'), '', engines(again), el('footer', {}, el('button', { type: 'button', class: 'primary', onclick: close }, t('done')))); again(); }

/* ---- Designs ---- */
function designs(take, stock) {
  const card = (page, name, note) => { const c = el('canvas', { width: 320, height: 109 }); thumb(c, page); return el('button', { type: 'button', class: 'design', onclick: () => { take(M.copy(page)); close(); } }, c, el('b', {}, name), el('span', {}, note)); };
  const ready = DESIGNS.map((d) => [d, compose(d, has, lang === 'es', kindOf)]).filter(([, p]) => p).map(([d, p]) => card(p, ...d[lang]));
  ready.push(card({ title: `${t('newPage')} ${stock ? S.model.pages.length + 1 : 1}`, widgets: [] }, t('blank'), t('blankNote')));
  const free = stock ? M.STOCK.filter((s) => !S.model.pages.some((p) => p.stock === s)) : [];
  return [stock ? el('h3', {}, t('ready')) : null, el('div', { class: 'designs' }, ...ready),
    free.length ? el('h3', {}, t('stock')) : null, free.length ? el('div', { class: 'designs' }, ...free.map((s) => card({ stock: s }, stockName(s), ''))) : null];
}
/** The first visit, and starting over. */
export function start() {
  const again = () => show(t(S.model.pages.length ? 'restart' : 'start'), t(S.model.pages.length ? 'replaces' : 'startNote'),
    el('h3', {}, t('step1')), engines(again), el('h3', {}, t('step2')),
    ...designs((p) => change(() => { S.model.pages = [p]; S.at.pages = 0; S.mode = 'pages'; S.picked = -1; })),
    el('footer', {}, t('haveFile'), ' ', el('button', { type: 'button', onclick: () => $('file').click() }, t('openFile'))));
  if (!S.car && !S.model.pages.length) setCar('diesel');
  fuel = ''; again();
}
export const gallery = () => { if (!S.model.pages.length) start(); else show(t('addTitle'), '', ...designs(addPage, true)); };

/* ---- Files ---- */
export async function openFile(file) {
  const text = await file.text(), error = S.live.load(text);
  forget();
  if (error) { say(t('bad', { file: file.name, line: error.line, reason: reason(error) }), true); hooks.render(); return; }
  close();
  change(() => { S.model = M.parse(text); S.mode = S.model.pages.length || !S.model.lists.length ? 'pages' : 'lists'; S.at = { pages: 0, lists: 0 }; S.picked = -1; });
  say(t('opened'));
}
export function toCar() {
  const { pages, lists, alerts } = S.model, set = Object.keys(alerts).length;
  const go = (mode, i) => () => { close(); open(i, mode); };
  const wrong = [...pages.map((p, i) => !p.stock && !p.widgets.length && [t('p_empty', { name: p.title }), go('pages', i)]), ...lists.map((l, i) => !l.values.length && [t('l_empty', { name: l.title }), go('lists', i)])].filter(Boolean);
  if (!pages.length && !lists.length && !set) { show(t('carTitle'), '', el('p', {}, t('nothing')), el('footer', {}, el('button', { type: 'button', class: 'primary', onclick: gallery }, t('useDesign')))); return; }
  const text = M.write(S.model), error = wrong.length ? null : S.live.load(text);
  forget();
  if (error) wrong.push([`${reason(error)} (${text.split('\n')[error.line - 1]})`, close]);
  if (wrong.length) {
    show(t('carTitle'), t('fixFirst'), el('ul', { class: 'wrong' }, ...wrong.map(([what, fix]) => el('li', {}, icon('warn'), el('span', {}, what), el('button', { type: 'button', onclick: fix }, t('fix'))))));
    return;
  }
  const what = [pages.length && plural('nPages', pages.length), lists.length && plural('nLists', lists.length), set && plural('nAlerts', set)].filter(Boolean);
  const direct = canWrite(), result = el('p', { role: 'status', class: 'result' });
  const tell = (key, bad) => { result.textContent = t(key); result.className = 'result ' + (bad ? 'bad' : 'good'); };
  const save = el('button', { type: 'button', class: 'primary' }, icon('usb'), t('save'));
  save.onclick = async () => { save.disabled = true; try { if (await writeUsb(text)) tell('saved'); } catch { tell('saveFailed', true); } save.disabled = false; };
  const pack = el('button', { type: 'button', class: direct ? '' : 'primary', onclick: () => { downloadZip(text); tell('downloaded'); } }, t('zip'));
  show(t('carTitle'), t('ready_', { what: what.length > 1 ? what.slice(0, -1).join(', ') + t('and') + what.at(-1) : what[0] }),
    el('ol', { class: 'steps' }, el('li', {}, el('b', {}, t('usb1'))),
      el('li', {}, el('b', {}, t('usb2')), el('div', { class: 'actions' }, direct ? save : null, pack), direct ? el('p', { class: 'note' }, t('usb2note')) : null, el('p', { class: 'note' }, `${direct ? 'ZIP: ' : ''}${t('zip2note')}`), direct ? null : el('p', { class: 'note' }, t('zipOnly')), result),
      el('li', {}, el('b', {}, t('usb3')), el('p', { class: 'path' }, 'Live', ...TEXT[lang].path.flatMap((p) => [icon('right'), p])))),
    el('p', { class: 'note' }, t('undoNote')));
}
