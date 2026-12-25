// The signals as the editor offers them: plain names, in groups, with the element that suits each one.
// scale: [min, max, middle zone, high zone] to start from when the user wants a scale of their own.
const S = (es, en, kind, scale, note) => ({ es, en, kind, scale, note });
const mg = [-5, 5, 2, 4];

export const CATALOG = {
  rpm: S('Revoluciones', 'Engine speed', 'gauge', [0, 6000, 4000, 5000]),
  boost: S('Presión del turbo', 'Boost pressure', 'gauge', [0, 2.5, 1.8, 2.2]),
  power: S('Potencia', 'Power', 'number', [0, 250, 150, 200], ['Calculada con el par y las revoluciones', 'Worked out from torque and engine speed']),
  torque: S('Par motor', 'Torque', 'number', [0, 700, 450, 600]),
  pedal: S('Pedal del acelerador', 'Accelerator pedal', 'bar', [0, 100, 60, 90]),
  coolant: S('Refrigerante', 'Coolant', 'number', [40, 130, 100, 115]),
  oil: S('Aceite', 'Oil', 'number', [40, 150, 115, 130]),
  iat: S('Aire de admisión', 'Intake air', 'number', [0, 80, 45, 60]),
  egt: S('Gases de escape', 'Exhaust gas', 'number', [0, 900, 650, 780]),
  map: S('Presión de admisión', 'Intake pressure', 'number', [500, 3500, 2500, 3000], ['Absoluta: incluye la atmosférica', 'Absolute: includes the atmosphere']),
  boost_target: S('Turbo que pide el motor', 'Boost the engine asks for', 'number', [500, 3500, 2500, 3000], ['Presión absoluta', 'Absolute pressure']),
  baro: S('Presión atmosférica', 'Atmospheric pressure', 'number', [600, 1100, 1000, 1050]),
  maf: S('Caudal de aire', 'Air flow', 'bar', [0, 300, 200, 260]),
  wastegate: S('Válvula del turbo', 'Wastegate', 'bar', [0, 100, 60, 90]),
  throttle: S('Mariposa', 'Throttle', 'bar', [0, 100, 60, 90]),
  rail: S('Presión del raíl', 'Rail pressure', 'bar', [0, 2000, 1500, 1800]),
  rail_target: S('Raíl que pide el motor', 'Rail the engine asks for', 'bar', [0, 2000, 1500, 1800]),
  injection: S('Combustible inyectado', 'Injected fuel', 'number', [0, 100, 60, 80]),
  fuel_low: S('Presión de baja', 'Low-pressure fuel', 'number', [0, 10, 6, 8]),
  ignition: S('Avance de encendido', 'Ignition advance', 'number', [-20, 50, 30, 40]),
  lambda1: S('Lambda, banco 1', 'Lambda, bank 1', 'number', [0.7, 1.3, 1.05, 1.15]),
  lambda2: S('Lambda, banco 2', 'Lambda, bank 2', 'number', [0.7, 1.3, 1.05, 1.15]),
  soot: S('Hollín del filtro', 'Filter soot', 'bar', [0, 60, 30, 45]),
  ash: S('Ceniza del filtro', 'Filter ash', 'bar', [0, 150, 80, 120]),
  regen: S('Regenerando ahora', 'Regenerating now', 'number', [0, 1, 0.5, 1]),
  regen_distance: S('Km desde la última regeneración', 'Distance since last regeneration', 'number', [0, 1000, 600, 800]),
  egt_dpf: S('Temperatura del filtro', 'Filter temperature', 'number', [0, 900, 600, 750]),
  dpf_diff: S('Resistencia del filtro', 'Filter back pressure', 'number', [0, 200, 80, 140], ['Diferencia de presión antes y después', 'Pressure difference before and after']),
  corr1: S('Corrección cilindro 1', 'Cylinder 1 correction', 'number', mg),
  corr2: S('Corrección cilindro 2', 'Cylinder 2 correction', 'number', mg),
  corr3: S('Corrección cilindro 3', 'Cylinder 3 correction', 'number', mg),
  corr4: S('Corrección cilindro 4', 'Cylinder 4 correction', 'number', mg),
  corr5: S('Corrección cilindro 5', 'Cylinder 5 correction', 'number', mg),
  corr6: S('Corrección cilindro 6', 'Cylinder 6 correction', 'number', mg),
};
export const GROUPS = [
  { id: 'main', keys: ['rpm', 'boost', 'power', 'torque', 'pedal'] },
  { id: 'temps', keys: ['coolant', 'oil', 'iat', 'egt'] },
  { id: 'air', keys: ['map', 'boost_target', 'baro', 'maf', 'wastegate', 'throttle'] },
  { id: 'fuel', keys: ['rail', 'rail_target', 'injection', 'fuel_low', 'ignition', 'lambda1', 'lambda2'] },
  { id: 'dpf', keys: ['soot', 'ash', 'regen', 'regen_distance', 'egt_dpf', 'dpf_diff'] },
  { id: 'cylinders', keys: ['corr1', 'corr2', 'corr3', 'corr4', 'corr5', 'corr6'] },
];
/** Colours that read well on the black screen of the car. */
export const COLORS = ['ffffff', 'ff5a5a', 'ff8a3c', 'ffd23c', '3ddc97', '4cc3ff', '7d8cff', 'ff7ad9'];
