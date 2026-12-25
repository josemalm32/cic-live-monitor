// Engines by the name people know them by, with the ECUs of engines.json that each one can have.
// The models are examples to find the engine, not a list of every car.
const E = (id, fuel, es, en, models, ...ecus) => ({ id, fuel, es, en, models, ecus });

export const CARS = [
  E('N47', 'diesel', '4 cilindros 2.0', '4 cylinders 2.0', '118d · 120d · 318d · 320d · 520d · X1 · X3', 'D70N47A0', 'D70N47B0', 'D71N47A0', 'D71N47B0', 'D71N47C0', 'D71N47D0', 'D72N47A0', 'D72N47B0', 'D73N47A0', 'D73N57E0', 'D70BX7A0', 'D75BX7A0'),
  E('N57', 'diesel', '6 cilindros 3.0', '6 cylinders 3.0', '325d · 330d · 530d · 535d · 730d · X5 · X6', 'D73N57A0', 'D73N57B0', 'D73N57C0', 'D73N57D0', 'D73N57E0', 'D72N47A0', 'D70BX7A0', 'D75BX7A0'),
  E('M57', 'diesel', '6 cilindros 3.0', '6 cylinders 3.0', '325d · 330d · 335d · 530d · 535d · X3 · X5', 'D50M57A0', 'D50M57A1', 'D50M57B1', 'D50M57C0', 'D50M57D0', 'D50M57E0', 'D50M57E1', 'D60M57A0', 'D60M57D0', 'D62M57A0', 'D62M57B0'),
  E('M47', 'diesel', '4 cilindros 2.0', '4 cylinders 2.0', '118d · 120d · 318d · 320d · 520d · X3', 'DDE50K47', 'D50M47A', 'D50M47B1', 'D60M47A0'),
  E('M67', 'diesel', 'V8', 'V8', '740d · 745d', 'D51MM670', 'D51SM670', 'D63MM670', 'D63SM670'),
  E('N45 / N46', 'petrol', '4 cilindros', '4 cylinders', '116i · 118i · 318i · 320i', 'ME9K_NG4', 'ME9N45', 'MEV9N46', 'MEV9N46L', 'MEV17N46', 'ME17N45'),
  E('N43', 'petrol', '4 cilindros', '4 cylinders', '118i · 318i · 320i · 520i', 'MSD80N43'),
  E('N13 / N20', 'petrol', '4 cilindros turbo', '4 cylinders, turbo', '116i · 320i · 328i · 528i · X1 · X3', 'MEVD1725', 'MEVD1724', 'MEVD174K'),
  E('N51 / N52', 'petrol', '6 cilindros', '6 cylinders', '325i · 330i · 525i · 530i · Z4', 'MSV70', 'MSV80', 'MSV90'),
  E('N53 / N54', 'petrol', '6 cilindros', '6 cylinders', '325i · 330i · 335i · 135i · 535i', 'MSD80', 'MSD87'),
  E('N55', 'petrol', '6 cilindros turbo', '6 cylinders, turbo', '135i · 335i · 535i · X3 · X5', 'MEVD17KW', 'MEVD176K', 'MEVD172', 'MEVD172Y', 'N55_ALP'),
  E('M54', 'petrol', '6 cilindros', '6 cylinders', '525i · 530i · 730i', 'MS450DS0'),
  E('N62', 'petrol', 'V8', 'V8', '540i · 545i · 550i · 750i', 'ME9E65_6', 'ME9N62', 'ME9N62_2', 'N62_TUE', 'N62_TUE2'),
  E('N63', 'petrol', 'V8 turbo', 'V8, turbo', '550i · 650i · 750i · X5 · X6', 'MSD85', 'MSD85Y', 'MSD85L6', 'MSD85YL6', 'N63TU_L0', 'N63TU_R0'),
  E('N73 / N74', 'petrol', 'V12', 'V12', '760i · Hydrogen 7', 'N73_L0', 'N73_R0', 'N73TU_L0', 'N73TU_R0', 'N73H_L0', 'N73H_R0', 'MSD87_L0', 'MSD87_R0'),
  E('M', 'petrol', 'S54 · S55 · S63 · S65 · S85', 'S54 · S55 · S63 · S65 · S85', 'M3 · M4 · M5 · M6 · Z4 M', 'MSS70', 'S55', 'MSS60', 'MS_S65', 'MS_S65_2', 'MS_S65_3', 'MSD85', 'S63TU_L0', 'S63TU_R0'),
  E('B38 / B48', 'petrol', '3 y 4 cilindros turbo', '3 and 4 cylinders, turbo', 'Mini', 'DME_BX8'),
  E('eDME', 'electric', 'Eléctrico', 'Electric', 'ActiveE', 'EDME82'),
];
/** For who does not know the engine. */
export const ANY = ['diesel', 'petrol'];

/** {diesel, any, all}: signals that some version of the engine gives, and those that all of them give. */
export function carSignals(id, engines) {
  const cars = ANY.includes(id) ? CARS.filter((c) => c.fuel === id) : CARS.filter((c) => c.id === id);
  if (!cars.length) return null;
  const sets = cars.flatMap((c) => c.ecus).map((e) => engines[e] ?? []);
  const any = new Set(sets.flat());
  // "Any diesel" says nothing about one car, so nothing is marked as doubtful there.
  const all = ANY.includes(id) ? any : new Set([...any].filter((s) => sets.every((o) => o.includes(s))));
  return { diesel: cars[0].fuel === 'diesel', any, all };
}
