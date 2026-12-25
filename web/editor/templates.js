// Starting points. Signals an engine lacks show "--" in the car, so each one keeps to what its engines have.
export const TEMPLATES = {
  sport: `LIVESCREENS 1
page "Sport"
gauge rpm 0 0 4 5
gauge boost 4 0 4 5
number power 8 0 4 2
number torque 8 2 4 2
number oil 8 4 2 1
number coolant 10 4 2 1
shift rpm 0 5 12 1
stock engine
stock charts
`,
  temperatures: `LIVESCREENS 1
page "Temperatures"
gauge coolant 0 0 4 5
gauge oil 4 0 4 5
bar iat 8 0 4 2
bar egt 8 2 4 2
number rpm 8 4 4 2
page "History"
chart coolant,oil 0 0 12 6
stock engine
`,
  diesel: `LIVESCREENS 1
page "Diesel"
bar soot 0 0 4 2
bar egt_dpf 4 0 4 2
number regen 8 0 4 2
number regen_distance 0 2 4 2
number dpf_diff 4 2 4 2
number ash 8 2 4 2
bar rail 0 4 6 2
bar rail_target 6 4 6 2
stock drive
stock engine
list "DPF"
value soot
value ash
value regen
value regen_distance
value egt_dpf
value dpf_diff
`,
  petrol: `LIVESCREENS 1
page "Petrol"
gauge rpm 0 0 4 5
number ignition 4 0 4 2
number throttle 8 0 4 2
number lambda1 4 2 4 2
number lambda2 8 2 4 2
number coolant 4 4 4 1
number oil 8 4 4 1
shift rpm 0 5 12 1
stock engine
`,
};
