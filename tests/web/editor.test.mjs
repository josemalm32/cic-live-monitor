import test from 'node:test';
import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import * as M from '../../web/editor/model.js';
import { DESIGNS, compose, tile } from '../../web/editor/designs.js';
import { CATALOG, GROUPS } from '../../web/editor/catalog.js';
import { CARS, ANY, carSignals } from '../../web/editor/cars.js';
import { TEXT } from '../../web/editor/i18n.js';
import { zip } from '../../web/editor/zip.js';
import { openPreview } from '../../web/editor/preview.js';

const live = await openPreview();
const engines = JSON.parse(readFileSync(new URL('../../web/editor/engines.json', import.meta.url), 'utf8'));
const file = (...pages) => M.write({ alerts: {}, lists: [], pages });

test('the test file: accepted by the app, and the same after reading and writing', () => {
  const text = readFileSync(new URL('./screens.txt', import.meta.url), 'utf8');
  assert.equal(live.load(text), null);
  const again = M.write(M.parse(text));
  assert.equal(live.load(again), null);
  assert.equal(again, text.replaceAll('\r', ''));
});
test('designs: accepted by the app for every engine, without holes and only with what it gives', () => {
  for (const id of [...ANY, ...CARS.map((c) => c.id)]) {
    const { any } = carSignals(id, engines), has = (k) => any.has(live.signals.indexOf(k));
    for (const d of DESIGNS) for (const spanish of [true, false]) {
      const page = compose(d, has, spanish, (k) => CATALOG[k].kind);
      if (!page) continue;
      assert.equal(live.load(file(page)), null, `${id} ${d.id}`);
      assert.ok(page.widgets.every((w) => w.signals.every(has)), `${id} ${d.id}`);
      assert.equal(page.widgets.reduce((n, w) => n + w.w * w.h, 0), M.COLS * M.ROWS, `${id} ${d.id}`);
    }
  }
  for (let n = 1; n <= 12; n++) assert.equal(tile(n, 0, 0, 12, 6).length, n);
});
test('every signal is in one group of the library, with a scale that the app takes', () => {
  assert.deepEqual(GROUPS.flatMap((g) => g.keys).sort(), [...live.signals].sort());
  assert.deepEqual(Object.keys(CATALOG).sort(), [...live.signals].sort());
  for (const [key, c] of Object.entries(CATALOG)) {
    const [min, max, z1, z2] = c.scale;
    assert.ok(M.goodScale({ min, max, z1, z2 }), key);
    assert.equal(live.load(file({ title: 'x', widgets: [{ kind: 'gauge', x: 0, y: 0, w: 3, h: 3, signals: [key], min, max, z1, z2 }] })), null, key);
  }
});
test('every ECU belongs to an engine that can be chosen', () => {
  assert.deepEqual([...new Set(CARS.flatMap((c) => c.ecus))].sort(), Object.keys(engines).sort());
  const n57 = carSignals('N57', engines);
  assert.ok(n57.diesel && n57.all.size > 20 && [...n57.all].every((s) => n57.any.has(s)));
  assert.equal(carSignals('nothing', engines), null);
});
const whole = (widgets) => widgets.reduce((n, w) => n + w.w * w.h, 0);
test('moving onto another element: they change places, or nothing happens', () => {
  const full = [{ kind: 'gauge', x: 0, y: 0, w: 6, h: 6, signals: ['rpm'] }, { kind: 'gauge', x: 6, y: 0, w: 6, h: 6, signals: ['oil'] }];
  const next = M.arrange(full, 0, { x: 6, y: 0, w: 6, h: 6 });
  assert.deepEqual(next.map((w) => w.x), [6, 0]);
  assert.equal(full[0].x, 0); // the original stays
  assert.equal(M.arrange(full, 0, { x: 3, y: 0, w: 6, h: 6 }), null);
  assert.equal(M.arrange(full, 0, { x: 0, y: 0, w: 2, h: 2 }), null);
  assert.equal(live.load(file({ title: 'x', widgets: next })), null);
});
test('a full page makes room by cutting an element, up to the limit of the app', () => {
  const page = { title: 'x', widgets: [{ kind: 'gauge', x: 0, y: 0, w: 6, h: 6, signals: ['rpm'] }, { kind: 'number', x: 6, y: 0, w: 6, h: 6, signals: ['oil'] }] };
  for (let n = 3; n <= M.MAX_WIDGETS; n++) {
    assert.equal(M.place(page, 'number'), null);
    const room = M.makeRoom(page, 'number');
    page.widgets = [...room.widgets, { kind: 'number', ...room.box, signals: ['iat'] }];
    assert.equal(live.load(file(page)), null);
    assert.equal(whole(page.widgets), 72);
  }
  assert.equal(page.widgets[0].w * page.widgets[0].h, 36); // the dial is the last to be cut
  assert.equal(M.makeRoom(page, 'number'), null);
});
test('changing the look keeps what the new one takes', () => {
  const from = [{ kind: 'gauge', x: 0, y: 0, w: 4, h: 5, signals: ['rpm'], color: 'ff0000', min: 0, max: 5000, z1: 3000, z2: 4000 }];
  assert.deepEqual(M.convert(from, 0, 'bar')[0], { kind: 'bar', x: 0, y: 0, w: 4, h: 5, signals: ['rpm'], color: 'ff0000', min: 0, max: 5000 });
  assert.equal(live.load(file({ title: 'x', widgets: M.convert(from, 0, 'number') })), null);
  const small = M.convert([{ kind: 'number', x: 10, y: 5, w: 2, h: 1, signals: ['oil'] }], 0, 'gauge');
  assert.deepEqual([small[0].x, small[0].y, small[0].w, small[0].h], [9, 3, 3, 3]);
  assert.equal(M.convert([...from, ...from, { ...from[0], kind: 'number' }], 2, 'gauge'), null);
});
test('an element asked for in a cell covers that cell', () => {
  const page = { widgets: [{ kind: 'number', x: 0, y: 0, w: 12, h: 4, signals: ['rpm'] }] };
  for (let x = 0; x < M.COLS; x++) for (const y of [4, 5]) {
    const box = M.placeAt(page, 'number', { x, y });
    assert.ok(M.fits(page, box, 'number') && M.overlap(box, { x, y, w: 1, h: 1 }));
  }
  assert.equal(M.placeAt(page, 'gauge', { x: 0, y: 5 }), null);
});
test('comments, quotes and byte order mark', () => {
  const m = M.parse('\uFEFFLIVESCREENS 1 # x\r\nalert oil 120\r\npage "A # b"\r\ntext "c  d" 0 0 1 1 color=FF0000 # e\r\nlist "Año"\r\nvalue rpm\r\n');
  assert.deepEqual(m, { alerts: { oil: 120 }, pages: [{ title: 'A # b', widgets: [{ kind: 'text', x: 0, y: 0, w: 1, h: 1, text: 'c  d', color: 'ff0000' }] }], lists: [{ title: 'Año', values: ['rpm'] }] });
  assert.equal(live.load(M.write(m)), null);
});
test('the limits of the editor are those of the app', () => {
  for (const [kind, k] of Object.entries(M.KINDS)) {
    const make = (w, h) => M.write({ alerts: {}, lists: [], pages: [{ title: 'x', widgets: [{ kind, x: 0, y: 0, w, h, ...(kind === 'text' ? { text: 'a' } : { signals: ['rpm'] }) }] }] });
    assert.equal(live.load(make(...k.min)), null, kind);
    assert.equal(live.load(make(k.min[0], k.min[1] - 1)).code, 6, kind);
    assert.equal(live.load(make(k.min[0] - 1, k.min[1])).code, 6, kind);
    const page = { title: 'x', widgets: [] };
    for (let box; (box = M.place(page, kind));) page.widgets.push({ kind, ...box, ...(kind === 'text' ? { text: 'a' } : { signals: ['rpm'] }) });
    assert.ok(page.widgets.length >= 1 && page.widgets.length <= k.most, kind);
    assert.equal(live.load(M.write({ alerts: {}, lists: [], pages: [page] })), null, kind);
  }
  const full = { alerts: { coolant: 180, oil: 180, boost: 4 }, pages: M.STOCK.map((stock) => ({ stock })), lists: Array.from({ length: M.MAX_LISTS }, () => ({ title: 'ñ'.repeat(23), values: live.signals.slice(0, M.MAX_VALUES) })) };
  while (full.pages.length < M.MAX_PAGES) full.pages.push({ title: 'x'.repeat(M.TITLE), widgets: [{ kind: 'text', x: 0, y: 0, w: 1, h: 1, text: 'a' }] });
  assert.equal(live.load(M.write(full)), null);
});
test('titles', () => {
  assert.equal(M.asciiTitle('Conducción "ñ" €'), 'Conduccion n ');
  assert.equal(M.listTitle('ñ'.repeat(40)), 'ñ'.repeat(23));
});
test('overlaps and edges are refused', () => {
  const w = { kind: 'number', x: 0, y: 0, w: 2, h: 1, signals: ['rpm'] }, page = { widgets: [w] };
  assert.ok(!M.fits(page, { x: 1, y: 0, w: 2, h: 1 }, 'number'));
  assert.ok(M.fits(page, { x: 1, y: 0, w: 2, h: 1 }, 'number', w));
  assert.ok(!M.fits(page, { x: 11, y: 0, w: 2, h: 1 }, 'number'));
});
test('both languages have the same texts, one for every reason of the app', () => {
  assert.deepEqual(Object.keys(TEXT.es).sort(), Object.keys(TEXT.en).sort());
  assert.equal(TEXT.es.errors.length, 13);
  assert.equal(TEXT.en.errors.length, 13);
});
test('zip', () => {
  const z = zip('CFW_DATA/n57-monitor/screens.txt', new TextEncoder().encode('123456789'));
  const v = new DataView(z.buffer);
  assert.equal(v.getUint32(0, true), 0x04034b50);
  assert.equal(v.getUint32(14, true), 0xcbf43926);
  const end = z.length - 22, central = v.getUint32(end + 16, true);
  assert.equal(v.getUint32(end, true), 0x06054b50);
  assert.equal(v.getUint32(central, true), 0x02014b50);
  assert.equal(central + v.getUint32(end + 12, true), end);
});
