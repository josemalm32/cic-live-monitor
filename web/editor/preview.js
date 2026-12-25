// The graphic view of the app (web/wasm) on a canvas.
import create from '../wasm/live.mjs';

export async function openPreview() {
  const live = await create();
  const encoder = new TextEncoder();
  const string = (at) => live.UTF8ToString(at);
  let width = 0;
  const api = {
    signals: [],
    open(w) {
      if (w === width) return;
      if (live._live_open(w)) throw new Error('preview');
      width = w;
      api.grid = ['left', 'top', 'cellWidth', 'cellHeight'].reduce((g, k, i) => ({ ...g, [k]: live._live_grid(i) }), {});
    },
    /** null if the app takes the file, or {code, line}. */
    load(text) {
      const bytes = encoder.encode(text);
      if (bytes.length >= live._live_text_size()) return { code: 1, line: 1 };
      live.HEAPU8.set(bytes, live._live_text());
      const code = live._live_load(bytes.length);
      return code ? { code, line: live._live_line() } : null;
    },
    engine(ids, diesel) {
      let low = 0, high = 0;
      for (const id of ids) if (id < 32) low |= 1 << id; else high |= 1 << (id - 32);
      live._live_engine(diesel ? 1 : 0, low, high);
    },
    unit: (id) => string(live._live_unit(id)),
    language(l) { live._live_language(l === 'es' ? 1 : 0); },
    drive(now) { live._live_drive(now); },
    /** Three minutes of driving on a page, so that its charts have something to show. The time it ends at. */
    past(page, now) {
      live._live_page(page);
      for (let i = 0; i < 180; i++) { live._live_drive(now += 1000); live._live_draw(now); }
      return now;
    },
    /** Paints a page on the canvas: 0-4 the standard ones, 5 and more those of the file. */
    draw(context, page, now, force) {
      live._live_page(page);
      if (!live._live_draw(now) && !force) return;
      const image = context.createImageData(width, 480), out = new Uint32Array(image.data.buffer);
      const from = new Uint32Array(live.HEAPU8.buffer, live._live_pixels(), out.length);
      for (let i = 0; i < out.length; i++) {
        const p = from[i];
        out[i] = 0xff000000 | (p & 0xff) << 16 | (p & 0xff00) | (p >>> 16 & 0xff);
      }
      context.putImageData(image, 0, 0);
    },
  };
  for (let i = 0; i < live._live_signals(); i++) api.signals.push(string(live._live_key(i)));
  api.open(1280);
  return api;
}
