// Signals of the CSV log. The numeric keys are the indexes of the "CSV log" table in README.md.

const S = (es, en, unit, digits) => ({ es, en, unit, digits });

export const SIGNALS = {
  0: S('RPM', 'RPM', 'rpm', 0),
  1: S('Refrigerante', 'Coolant', '°C', 0),
  2: S('Aceite', 'Oil', '°C', 0),
  3: S('Admisión absoluta', 'Manifold (absolute)', 'hPa', 0),
  4: S('Presión atmosférica', 'Atmospheric pressure', 'hPa', 0),
  5: S('Par motor', 'Engine torque', 'Nm', 0),
  6: S('Turbo objetivo (absoluto)', 'Boost target (absolute)', 'hPa', 0),
  7: S('Rail', 'Rail pressure', 'bar', 0),
  8: S('Rail objetivo', 'Rail target', 'bar', 0),
  9: S('Aire de admisión', 'Intake air', '°C', 0),
  10: S('Caudal de aire', 'Air mass flow', 'g/s', 1),
  11: S('Inyección', 'Injection quantity', 'mg', 1),
  12: S('Escape', 'Exhaust', '°C', 0),
  13: S('Entrada DPF', 'DPF inlet', '°C', 0),
  14: S('Diferencial DPF', 'DPF pressure drop', 'hPa', 1),
  15: S('Hollín', 'Soot mass', 'g', 1),
  16: S('Ceniza', 'Ash mass', 'g', 1),
  17: S('Regeneración activa', 'Regeneration active', '', 0),
  18: S('Desde la regeneración', 'Distance since regeneration', 'km', 0),
  19: S('Acelerador', 'Accelerator pedal', '%', 0),
  20: S('Corrección cil. 1', 'Correction cyl. 1', 'mg', 2),
  21: S('Corrección cil. 2', 'Correction cyl. 2', 'mg', 2),
  22: S('Corrección cil. 3', 'Correction cyl. 3', 'mg', 2),
  23: S('Corrección cil. 4', 'Correction cyl. 4', 'mg', 2),
  24: S('Corrección cil. 5', 'Correction cyl. 5', 'mg', 2),
  25: S('Corrección cil. 6', 'Correction cyl. 6', 'mg', 2),
  26: S('Avance de encendido', 'Ignition advance', '°', 1),
  27: S('Lambda banco 1', 'Lambda bank 1', '', 3),
  28: S('Lambda banco 2', 'Lambda bank 2', '', 3),
  29: S('Mariposa', 'Throttle', '%', 0),
  30: S('Wastegate', 'Wastegate', '%', 0),
  31: S('Baja presión gasolina', 'Low-pressure fuel', 'bar', 2),
  32: S('Turbo (relativo)', 'Boost (relative)', 'bar', 2),
  33: S('Potencia estimada', 'Estimated power', 'kW', 0),
  34: S('Diferencial DPF filtrado', 'DPF pressure drop, filtered', 'hPa', 1),
  35: S('Diferencial DPF sin corregir', 'DPF pressure drop, uncorrected', 'hPa', 1),
  speed: S('Velocidad', 'Speed', 'km/h', 0),
  speed_gps: S('Velocidad según posición (aprox.)', 'Speed from position (approx.)', 'km/h', 0),
};

// Signals of one group share a chart, so all of them must have the same unit.
export const GROUPS = [
  { id: 'speed', keys: ['speed', 'speed_gps'], on: true },
  { id: 'rpm', keys: ['0'], on: true },
  { id: 'pedal', keys: ['19', '29'], on: true },
  { id: 'boost', keys: ['3', '6', '4'], on: true },
  { id: 'boostRel', keys: ['32'] },
  { id: 'rail', keys: ['7', '8'], on: true },
  { id: 'power', keys: ['33'] },
  { id: 'torque', keys: ['5'] },
  { id: 'temps', keys: ['1', '2', '9'], on: true },
  { id: 'exhaust', keys: ['12', '13'] },
  { id: 'air', keys: ['10'] },
  { id: 'injection', keys: ['11'] },
  { id: 'corrections', keys: ['20', '21', '22', '23', '24', '25'] },
  { id: 'dpfDrop', keys: ['14', '34', '35'] },
  { id: 'soot', keys: ['15', '16'] },
  { id: 'regen', keys: ['17'] },
  { id: 'regenDistance', keys: ['18'] },
  { id: 'ignition', keys: ['26'] },
  { id: 'lambda', keys: ['27', '28'] },
  { id: 'wastegate', keys: ['30'] },
  { id: 'fuelLow', keys: ['31'] },
];

const POSITION = new Set(['lat', 'lon']);

/** Groups that this trip has values for. Unknown signals of a newer version get a chart each. */
export function tripGroups(trip) {
  const has = (k) => trip.series[k] !== undefined;
  const known = new Set(GROUPS.flatMap((g) => g.keys));
  const groups = GROUPS.map((g) => ({ ...g, all: g.keys, keys: g.keys.filter(has) })).filter((g) => g.keys.length);
  for (const k of Object.keys(trip.series)) {
    if (!known.has(k) && !POSITION.has(k)) groups.push({ id: `x-${k}`, keys: [k], all: [k] });
  }
  return groups;
}

export function signalInfo(key, lang, units = {}) {
  const s = SIGNALS[key];
  if (s) return { name: s[lang], unit: s.unit, digits: s.digits };
  return { name: key, unit: units[key] || '', digits: 2 };
}
