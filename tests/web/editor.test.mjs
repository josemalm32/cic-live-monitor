import test from 'node:test';
import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import * as M from '../../web/editor/model.js';
import { TEMPLATES } from '../../web/editor/templates.js';
import { TEXT } from '../../web/editor/i18n.js';
import { zip } from '../../web/editor/zip.js';
import { openPreview } from '../../web/editor/preview.js';

const live = await openPreview();

test('templates and the test file: accepted by the app, and the same after reading and writing', () => {
  for (const text of [...Object.values(TEMPLATES), readFileSync(new URL('./screens.txt', import.meta.url), 'utf8')]) {
    assert.equal(live.load(text), null);
    const again = M.write(M.parse(text));
    assert.equal(live.load(again), null);
    assert.equal(again, text.replaceAll('\r', ''));
  }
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
