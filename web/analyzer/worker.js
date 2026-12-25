import { LogParser, sortFiles, removePosition } from './parser.js';

self.onmessage = async ({ data }) => {
  const { id, type } = data;
  try {
    const files = sortFiles(data.files);
    if (type === 'strip') {
      const texts = [];
      for (const f of files) texts.push(await f.text());
      self.postMessage({ id, result: new Blob([removePosition(texts)], { type: 'text/csv' }) });
      return;
    }
    const parser = new LogParser();
    for (const f of files) parser.addFile(f.name, await f.text());
    const result = parser.finish();
    const buffers = result.trips.flatMap((t) => [t.times.buffer, ...Object.values(t.series).map((s) => s.buffer)]);
    self.postMessage({ id, result }, buffers);
  } catch (e) {
    self.postMessage({ id, error: String(e?.message || e) });
  }
};
