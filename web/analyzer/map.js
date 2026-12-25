import * as L from '../vendor/leaflet/leaflet-src.esm.js';
import { el } from './dom.js';
import { colorSteps, stepOf, LIMITS } from './calc.js';
import { signalInfo } from './signals.js';
import { t, lang, number } from './i18n.js';

// One hue, light to dark, over a dark edge so that the light end is visible on the tiles.
const RAMP = ['#cce3fd', '#84b9f3', '#338ced', '#1b64be', '#0e3d7e'];
const NO_DATA = '#9c9c9c';

export class RouteMap {
  constructor(root, legend, onPick) {
    this.legend = legend;
    this.map = L.map(root, { preferCanvas: true, zoomSnap: 0.5 });
    L.tileLayer('https://tile.openstreetmap.org/{z}/{x}/{y}.png', {
      maxZoom: 19,
      attribution: '© <a href="https://www.openstreetmap.org/copyright">OpenStreetMap</a> contributors',
    }).addTo(this.map);
    this.route = L.layerGroup().addTo(this.map);
    this.marker = L.circleMarker([0, 0], { radius: 7, color: '#191919', weight: 2, fillColor: '#fff', fillOpacity: 1, interactive: false, renderer: L.svg({ pane: 'markerPane' }) });
    this.map.on('mousemove', (e) => this.#pick(e, onPick, false));
    this.map.on('click', (e) => this.#pick(e, onPick, true));
    new ResizeObserver(() => this.map.invalidateSize()).observe(root);
  }

  setTrip(trip) {
    this.trip = trip;
    const { lat, lon } = trip.series;
    this.fixes = [];
    for (let i = 0; i < lat.length; i++) if (Number.isFinite(lat[i])) this.fixes.push(i);
    this.marker.remove();
    this.map.invalidateSize();
    this.map.fitBounds(L.latLngBounds(this.fixes.map((i) => [lat[i], lon[i]])), { padding: [24, 24], maxZoom: 17, animate: false });
  }

  colorBy(key) {
    const { times, series, units } = this.trip, { lat, lon } = series, values = series[key];
    const steps = values && colorSteps(values, RAMP.length);
    const colorAt = (i) => (steps && Number.isFinite(values[i]) ? RAMP[stepOf(steps, values[i])] : NO_DATA);
    this.route.clearLayers();
    const pieces = [];
    let missing = !steps;
    this.fixes.forEach((i, k) => {
      const before = this.fixes[k - 1], color = colorAt(i), last = pieces[pieces.length - 1], at = [lat[i], lon[i]];
      if (color === NO_DATA) missing = true;
      if (k === 0 || times[i] - times[before] > LIMITS.gap) pieces.push({ color, path: [at] });
      else if (color === last.color) last.path.push(at);
      else pieces.push({ color, path: [last.path[last.path.length - 1], at] });
    });
    const options = { interactive: false, lineCap: 'round' };
    for (const p of pieces) L.polyline(p.path, { ...options, color: '#191919', weight: 8 }).addTo(this.route);
    for (const p of pieces) L.polyline(p.path, { ...options, color: p.color, weight: 5 }).addTo(this.route);
    this.#legend(steps, signalInfo(key, lang, units), missing);
  }

  #legend(steps, info, missing) {
    const item = (color, text) => el('span', {}, el('span', { class: 'key', color }), text);
    const items = [];
    if (steps) {
      const digits = steps.edges.length && steps.edges[0] - steps.lo < 1 ? Math.max(info.digits, 2) : info.digits;
      const n = (v) => number(v, digits), e = steps.edges;
      if (!e.length) items.push(item(RAMP[0], n(steps.lo)));
      else {
        items.push(item(RAMP[0], `< ${n(e[0])}`));
        for (let k = 1; k < e.length; k++) items.push(item(RAMP[k], `${n(e[k - 1])} – ${n(e[k])}`));
        items.push(item(RAMP[e.length], `≥ ${n(e[e.length - 1])}`));
      }
      if (info.unit) items.push(info.unit);
    }
    if (missing) items.push(item(NO_DATA, t('noData')));
    this.legend.replaceChildren(...items);
  }

  setCursor(time, index) {
    const { lat, lon } = this.trip.series;
    if (index < 0 || !Number.isFinite(lat[index])) { this.marker.remove(); return; }
    this.marker.setLatLng([lat[index], lon[index]]).addTo(this.map);
  }

  #pick(event, onPick, click) {
    if (!this.fixes?.length) return;
    const { lat, lon } = this.trip.series, p = event.latlng, k = Math.cos((p.lat * Math.PI) / 180);
    let best = -1, d = Infinity;
    for (const i of this.fixes) {
      const x = (lon[i] - p.lng) * k, y = lat[i] - p.lat, now = x * x + y * y;
      if (now < d) { d = now; best = i; }
    }
    if (this.map.latLngToContainerPoint([lat[best], lon[best]]).distanceTo(event.containerPoint) > 30) return;
    onPick(this.trip.times[best], click);
  }
}
