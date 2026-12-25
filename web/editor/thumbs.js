// Small pictures of pages, drawn by a second copy of the app so that the big preview is not disturbed.
import { openPreview } from './preview.js';
import { S } from './state.js';
import { lang } from '../analyzer/i18n.js';
import * as M from './model.js';

const WIDTH = 1280, SHOWN = 436; // the tabs, below SHOWN, are left out
let live, sheet, context, engine, clock = 100000;
const surface = (width, height) => Object.assign(document.createElement('canvas'), { width, height });
const done = new Map(); // what each canvas shows, by its text

export const hasChart = (page) => page.stock === 'charts' || !!page.widgets?.some((w) => w.kind === 'chart');
export async function openThumbs() {
  live = await openPreview();
  sheet = surface(WIDTH, 480); context = sheet.getContext('2d');
}
/** Paints a page on a small canvas. A page that cannot be drawn leaves it black. */
export function thumb(canvas, page) {
  const out = canvas.getContext('2d');
  out.fillStyle = '#000'; out.fillRect(0, 0, canvas.width, canvas.height);
  if (!page.stock && !page.widgets.length) return;
  const key = `${S.car} ${lang}`;
  if (engine !== key) {
    engine = key; done.clear(); live.language(lang);
    live.engine(S.signals ? [...S.signals.any] : live.signals.keys(), !S.signals || S.signals.diesel);
    live.drive(clock);
  }
  const text = M.write({ alerts: {}, lists: [], pages: [page] });
  let picture = done.get(text);
  if (!picture) {
    if (live.load(text)) return;
    const at = page.stock ? M.STOCK.indexOf(page.stock) : 5;
    if (hasChart(page)) clock = live.past(at, clock);
    live.draw(context, at, clock, true);
    picture = surface(canvas.width, canvas.height);
    const small = picture.getContext('2d');
    small.imageSmoothingQuality = 'high';
    small.drawImage(sheet, 0, 0, WIDTH, SHOWN, 0, 0, canvas.width, canvas.height);
    if (done.size > 60) done.clear();
    done.set(text, picture);
  }
  out.drawImage(picture, 0, 0);
}
