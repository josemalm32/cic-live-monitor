// Line icons on a 24 x 24 grid.
const PATHS = {
  gauge: 'M4.5 18a9 9 0 1 1 15 0M12 13l4-5M12 13h.01',
  number: 'M4 9h16M4 15h16M10 4 8 20M16 4l-2 16',
  bar: 'M3 9h18v6H3zM3 12h11M5 9v6M8 9v6M11 9v6',
  shift: 'M4 12h.01M8 12h.01M12 12h.01M16 12h.01M20 12h.01',
  chart: 'M4 4v16h16M7 15l4-5 3 3 5-7',
  text: 'M5 6V4h14v2M12 4v16M9 20h6',
  undo: 'M8 5 4 9l4 4M4 9h10a6 6 0 0 1 0 12h-3', redo: 'm16 5 4 4-4 4M20 9H10a6 6 0 0 0 0 12h3',
  plus: 'M12 5v14M5 12h14', close: 'M6 6l12 12M18 6 6 18', up: 'M6 15l6-6 6 6', down: 'm6 9 6 6 6-6', left: 'm15 6-6 6 6 6', right: 'm9 6 6 6-6 6',
  trash: 'M4 7h16M9 7V4h6v3M6 7l1 13h10l1-13M10 11v5M14 11v5', copy: 'M9 9h11v11H9zM5 15H4V4h11v1',
  play: 'M7 5l12 7-12 7z', pause: 'M8 5v14M16 5v14', car: 'M4 16v-4l2-6h12l2 6v4zM4 12h16M7 16v2M17 16v2',
  usb: 'M12 21V4M9 7l3-3 3 3M12 17l-5-4v-3M12 14l5-3V8M6 10h2M16 8h2', search: 'M10.5 17a6.5 6.5 0 1 0 0-13 6.5 6.5 0 0 0 0 13zM15.5 15.5 20 20',
  check: 'm5 12 5 5 9-10', warn: 'M12 4 2.5 20h19zM12 10v4M12 17h.01',
};
export function icon(name) {
  const make = (tag, props) => { const e = document.createElementNS('http://www.w3.org/2000/svg', tag); for (const k in props) e.setAttribute(k, props[k]); return e; };
  const svg = make('svg', { viewBox: '0 0 24 24', class: 'icon', 'aria-hidden': 'true' });
  svg.append(make('path', { d: PATHS[name] }));
  return svg;
}
