// The preview of the editor must be the picture of the app, pixel by pixel. The expected hashes come from
// parity.c, built with the LVGL of the CFW SDK (tests/test_web.py runs both).
import test from 'node:test';
import assert from 'node:assert/strict';
import {readFileSync} from 'node:fs';
import create from '../../web/wasm/live.mjs';

test('preview equals the app', {skip: !process.env.LIVE_PARITY && 'run from tests/test_web.py'}, async () => {
  const live = await create();
  const file = readFileSync(new URL('./screens.txt', import.meta.url));
  const lines = [];
  live.HEAPU8.set(file, live._live_text());
  for (const width of [1280, 800]) {
    assert.equal(live._live_open(width), 0);
    assert.equal(live._live_load(file.length), 0);
    for (let page = 0; page < 10; page++) {
      live._live_language(page & 1);
      live._live_page(page);
      for (let s = 0; s < 60; s++) { live._live_drive(s * 1000); live._live_draw(s * 1000); }
      let h = 2166136261;
      const at = live._live_pixels();
      for (let i = 0; i < width * 480 * 4; i++) h = Math.imul(h ^ live.HEAPU8[at + i], 16777619) >>> 0;
      lines.push(`${width} ${live._live_shown()} ${h.toString(16).padStart(8, '0')}`);
    }
  }
  assert.deepEqual(lines, readFileSync(process.env.LIVE_PARITY, 'utf8').trim().split(/\r?\n/));
});
