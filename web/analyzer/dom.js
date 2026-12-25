export const $ = (id) => document.getElementById(id);

/** el('td', {class: 'x', onclick: f}, 'text', node). Text always goes in as text, never as HTML. */
export function el(tag, props = {}, ...children) {
  const e = document.createElement(tag);
  for (const [k, v] of Object.entries(props)) {
    if (k === 'color') e.style.background = v;
    else if (k in e) e[k] = v;
    else e.setAttribute(k === 'class' ? 'class' : k, v);
  }
  e.append(...children.filter((c) => c !== null && c !== undefined));
  return e;
}

export function table(head, rows) {
  return el('div', { class: 'scroll' }, el('table', {},
    el('thead', {}, el('tr', {}, ...head.map((h) => el('th', { scope: 'col' }, h)))),
    el('tbody', {}, ...rows.map((r) => el('tr', {}, ...r.map((c) => el('td', {}, c)))))));
}

export const css = (name) => getComputedStyle(document.documentElement).getPropertyValue(name).trim();
export const COLORS = ['--s1', '--s2', '--s3', '--s4', '--s5', '--s6'];
