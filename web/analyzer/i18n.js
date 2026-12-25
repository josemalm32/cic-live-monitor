export const TEXT = {
  es: {
    title: 'Analizador de registros', home: 'Inicio', editor: 'Editor de pantallas',
    intro: 'Abre los archivos session-*.csv que BMW CIC Live Monitor copia a la memoria USB. Se leen en este navegador y no se suben a ningún sitio.',
    mapNote: 'Si el registro tiene posición, el mapa pide a OpenStreetMap las imágenes de esa zona.',
    open: 'Abrir CSV', drop: 'o suelta aquí los archivos', add: 'Añadir CSV', clear: 'Cerrar todo',
    strip: 'Descargar CSV sin posición', stripHint: 'Quita la latitud y la longitud. La velocidad se conserva.',
    reading: 'Leyendo…', trip: 'Trayecto', simulated: 'Datos simulados, no del coche',
    samples: 'muestras', files: 'archivos', file: 'archivo',
    badHeader: 'no es un registro de Live Monitor', badRows: 'filas dañadas, ignoradas', failed: 'No se pudo leer:',
    noTrips: 'Los archivos no tienen datos.', noValues: 'Este trayecto no tiene valores.',
    charts: 'Gráficas', signals: 'Señales', zoomHint: 'Arrastra sobre una gráfica para ampliar. Doble clic para verla entera.',
    zoomIn: 'Ampliar', zoomOut: 'Reducir', earlier: 'Atrás', later: 'Adelante', zoomAll: 'Ver todo',
    signal: 'Señal', atCursor: 'Cursor', min: 'Mín.', max: 'Máx.', mean: 'Media', noSelection: 'Elige alguna señal.',
    map: 'Mapa', colorBy: 'Color según', noData: 'sin dato', distance: 'Recorrido',
    pulls: 'Aceleraciones',
    pullsNote: 'Tramos con pedal al {pedal} % o más y RPM subiendo al menos {rise}. El registro toma más o menos una muestra por segundo, así que los picos y los tiempos son aproximados.',
    pullsThrottle: 'Este registro no tiene pedal: se usa la mariposa.',
    noPulls: 'No hay tramos así en este trayecto.', pullsNoData: 'Hacen falta las RPM y el acelerador.',
    show: 'Comparar', start: 'Inicio', duration: 'Duración', rpmRange: 'RPM', power: 'Potencia', torque: 'Par', boost: 'Turbo',
    at: 'a', pull: 'Tramo', goTo: 'Ver en las gráficas',
    accel: 'Tiempos aproximados', accelNote: 'Interpolados entre muestras.',
    accelGps: 'La velocidad se calcula con la posición.', accelNone: 'Ninguno en este trayecto', accelNoData: 'El registro no tiene velocidad ni posición.',
    margin: 'margen',
    report: 'Informe', reportNote: 'Valores que pasan los límites de esta herramienta. No son límites de BMW ni un diagnóstico.',
    nothing: 'Nada por encima del límite.', notChecked: 'Sin comprobar: el registro no tiene estas señales.',
    r_rail: 'Presión del rail lejos del objetivo', l_rail: 'Límite: {percent} % del objetivo y al menos {bar} bar, durante {seconds} s.',
    r_boost: 'Turbo lejos del objetivo', l_boost: 'Límite: {hPa} hPa durante {seconds} s, solo cuando el objetivo pasa de la presión atmosférica en {request} hPa.',
    r_temps: 'Temperaturas altas', l_temps: 'Límites durante {seconds} s: {list}.',
    r_corrections: 'Correcciones de cilindro altas', l_corrections: 'Límite: ±{mg} mg por ciclo durante {seconds} s.',
    r_regens: 'Regeneraciones del DPF', l_regens: 'Tramos con la regeneración activa.', noRegens: 'Ninguna en este trayecto.',
    r_errors: 'Respuestas que faltan del motor', l_errors: 'Filas de error del registro, por motivo y petición.', noErrors: 'No hay filas de error.',
    value: 'Valor', target: 'Objetivo', limit: 'Límite', soot: 'Hollín', maxTemp: 'Temp. máx.', state: 'Estado',
    complete: 'completa', openStart: 'ya activa al empezar', openEnd: 'sin final en el registro',
    reason: 'Motivo', request: 'Petición', count: 'Veces', first: 'Primera', last: 'Última', more: 'y {n} más',
    language: 'English',
  },
  en: {
    title: 'Log analyzer', home: 'Home', editor: 'Screen editor',
    intro: 'Open the session-*.csv files that BMW CIC Live Monitor copies to the USB stick. They are read in this browser and never uploaded.',
    mapNote: 'If the log has position, the map asks OpenStreetMap for the images of that area.',
    open: 'Open CSV', drop: 'or drop the files here', add: 'Add CSV', clear: 'Close all',
    strip: 'Download CSV without position', stripHint: 'Removes latitude and longitude. Speed is kept.',
    reading: 'Reading…', trip: 'Trip', simulated: 'Simulated data, not from the car',
    samples: 'samples', files: 'files', file: 'file',
    badHeader: 'is not a Live Monitor log', badRows: 'damaged rows, ignored', failed: 'Could not read:',
    noTrips: 'The files have no data.', noValues: 'This trip has no values.',
    charts: 'Charts', signals: 'Signals', zoomHint: 'Drag across a chart to zoom. Double-click to see it whole.',
    zoomIn: 'Zoom in', zoomOut: 'Zoom out', earlier: 'Earlier', later: 'Later', zoomAll: 'Show all',
    signal: 'Signal', atCursor: 'Cursor', min: 'Min', max: 'Max', mean: 'Mean', noSelection: 'Choose a signal.',
    map: 'Map', colorBy: 'Colour by', noData: 'no value', distance: 'Distance',
    pulls: 'Pulls',
    pullsNote: 'Stretches with the pedal at {pedal} % or more and RPM rising by at least {rise}. The log takes about one sample per second, so peaks and times are approximate.',
    pullsThrottle: 'This log has no pedal: the throttle is used.',
    noPulls: 'There are none in this trip.', pullsNoData: 'RPM and pedal are needed.',
    show: 'Compare', start: 'Start', duration: 'Duration', rpmRange: 'RPM', power: 'Power', torque: 'Torque', boost: 'Boost',
    at: 'at', pull: 'Pull', goTo: 'Show in charts',
    accel: 'Approximate times', accelNote: 'Interpolated between samples.',
    accelGps: 'Speed is calculated from position.', accelNone: 'None in this trip', accelNoData: 'The log has no speed or position.',
    margin: 'margin',
    report: 'Report', reportNote: 'Values beyond the limits of this tool. They are not BMW limits and not a diagnosis.',
    nothing: 'Nothing beyond the limit.', notChecked: 'Not checked: the log lacks these signals.',
    r_rail: 'Rail pressure far from target', l_rail: 'Limit: {percent} % of the target and at least {bar} bar, for {seconds} s.',
    r_boost: 'Boost far from target', l_boost: 'Limit: {hPa} hPa for {seconds} s, only when the target is {request} hPa above atmospheric pressure.',
    r_temps: 'High temperatures', l_temps: 'Limits for {seconds} s: {list}.',
    r_corrections: 'High cylinder corrections', l_corrections: 'Limit: ±{mg} mg per stroke for {seconds} s.',
    r_regens: 'DPF regenerations', l_regens: 'Stretches with the regeneration active.', noRegens: 'None in this trip.',
    r_errors: 'Missing engine replies', l_errors: 'Error rows of the log, by reason and request.', noErrors: 'There are no error rows.',
    value: 'Value', target: 'Target', limit: 'Limit', soot: 'Soot', maxTemp: 'Max. temp.', state: 'State',
    complete: 'complete', openStart: 'already active at the start', openEnd: 'no end in the log',
    reason: 'Reason', request: 'Request', count: 'Times', first: 'First', last: 'Last', more: 'and {n} more',
    language: 'Español',
  },
};

const KEY = 'cic-live-lang';
const saved = () => { try { return localStorage.getItem(KEY); } catch { return null; } };

export let lang = 'en';
export function startLanguage() {
  const s = saved();
  lang = TEXT[s] ? s : (navigator.language || '').toLowerCase().startsWith('es') ? 'es' : 'en';
}
export function setLanguage(l) {
  lang = l;
  try { localStorage.setItem(KEY, l); } catch { /* private mode: only this visit */ }
}

export const t = (key, vars = {}) => TEXT[lang][key].replace(/\{(\w+)\}/g, (_, k) => vars[k]);

export const number = (v, digits = 0) => (Number.isFinite(v)
  ? v.toLocaleString(lang, { minimumFractionDigits: digits, maximumFractionDigits: digits, useGrouping: Math.abs(v) >= 10000 }) : '–');

export function clock(seconds) {
  const s = Math.max(0, Math.round(seconds)), h = Math.floor(s / 3600);
  const two = (n) => String(n).padStart(2, '0');
  return h ? `${h}:${two(Math.floor(s / 60) % 60)}:${two(s % 60)}` : `${Math.floor(s / 60)}:${two(s % 60)}`;
}
