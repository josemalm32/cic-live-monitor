# BMW CIC Live Monitor

**Live engine data on the original BMW CIC HIGH screen.** RPM, boost, power, temperatures, rail
pressure, DPF state, ignition and lambda, read straight from the engine ECU and shown full screen,
driven with the iDrive controller. No cable, no laptop, no adapter.

Runs as an isolated [CFW](https://github.com/josemalm32/cic-plugin-framework) app on BMW E and F series cars with CIC HIGH.

![Driving page, gauges layout](docs/images/drive-gauges.png)

## Highlights

- **85 built-in engine profiles** for E and F series: diesel N47, N57, M57, B37/B47 and petrol N54, N55,
  N20, N63, S55, S63 and more. The ECU is identified automatically and the matching profile is loaded.
- **Four Driving layouts**: analogue gauges, digital with shift lights, level bars and a minimal view.
- **Lean rendering**: only what changes is redrawn, needles glide between samples.
- **Diesel and petrol pages**: DPF soot, ash and regeneration on diesels; ignition advance, lambda,
  throttle, wastegate and low-pressure fuel on petrol engines.
- **Charts** of any three signals over five minutes.
- **Personal alerts** for coolant, oil and boost, session peaks, CSV logging with export to USB.
- **Your own screens**: design pages and lists in the [screen editor](https://josemalm32.github.io/cic-live-monitor/editor.html)
  and import them from the USB drive.
- **Read-only by design**: the monitor never writes, codes or clears anything in the car.
- English and Spanish, following the CIC language.

## Two views

The entry opens a menu. **Graphic view** is the full-screen monitor. The other rows open the same values as normal BMW
lists: Driving, Engine, DPF or Petrol, and Settings.

![Driving page as a BMW list](docs/images/bmw-driving.png)

In the lists, press a value to see the session peaks, and use OPTION to reset them, export the logs or turn the CSV log on.
BACK returns to the menu. Charts and the Driving layouts exist only in the graphic view. Both views share the settings.

## Driving layouts

Move the controller up or down on the Driving page to switch layouts. The choice is remembered.
Engines without boost, torque or oil temperature show other signals they do have in their place.

| Gauges | Digital |
| --- | --- |
| ![Gauges layout](docs/images/drive-gauges.png) | ![Digital layout with shift lights](docs/images/drive-digital.png) |
| **Bars** | **Minimal** |
| ![Bars layout](docs/images/drive-bars.png) | ![Minimal layout](docs/images/drive-minimal.png) |

The shift lights fill green, yellow and red with engine speed. The RPM scale follows the engine: diesel
or petrol.

## Pages

| Engine (diesel) | Engine (petrol) |
| --- | --- |
| ![Diesel engine page](docs/images/engine.png) | ![Petrol engine page](docs/images/petrol-engine.png) |
| **DPF** | **Petrol** |
| ![DPF regeneration](docs/images/dpf.png) | ![Ignition, lambda, throttle, wastegate and fuel pressure](docs/images/petrol.png) |
| **Charts** | **Settings** |
| ![Five-minute history](docs/images/charts.png) | ![Monitor settings](docs/images/settings.png) |
| **800 x 480 screens** | |
| ![Gauges on an 800 x 480 CIC](docs/images/drive-gauges-800.png) | |

Only the pages and values the ECU provides are shown. Diesel engines get the **DPF** page, petrol
engines the **Petrol** page in the same place. The whole screen is used for data: the ECU found is
shown in **Settings**, and a short status bar appears above the tabs only for alerts and while the engine does not answer.

The monitor does not read fault codes. [BMW Diagnostics](https://github.com/josemalm32/cic-bmw-diagnostics) reads and clears
those of every control unit.

## Your own screens

The [screen editor](https://josemalm32.github.io/cic-live-monitor/editor.html) runs in the browser and previews the pages with
the drawing code of the app. Without a file of your own, the app keeps its standard screens.

![Page made with the editor](docs/images/own-screen.png)

1. Choose your engine and a ready-made design, or start from a blank page. Only the values your engine gives are offered.
2. Click a value to put it on the screen, or drag it there. Drag an element to move it and pull its edges to resize it. The BMW
   lists and the alerts have their own tabs.
3. Press **Take to the car**. Chrome and Edge save the design straight to the USB drive; other browsers download a ZIP to extract
   to the root of the drive.
4. In the car, open **Settings > Import screens from USB**. **Back to the standard screens** undoes it.

The file is plain text; [its format](docs/screens.md) is documented.

## Engine coverage

| Family | ECUs | Values |
| --- | --- | --- |
| N57 diesel | D73N57 A0 to E0 | 25 to 27: boost, rail, injection, cylinder corrections, full DPF |
| N47 / B37 / B47 diesel | D70 to D75 | 24 to 25, full DPF |
| M57 / M47 diesel | DDE 6 | 21 to 23, incl. cylinder corrections (smooth-running control) |
| M57 / M47 diesel | DDE 5 | 9 to 15 |
| N54 / N53 petrol | MSD80, MSD81 | 16, incl. ignition, lambda per bank, wastegate, low-pressure fuel |
| N54 / N55 F series | MSD87, N55 | 11 to 12 |
| N20 / N13 / N63 / S55 / S63 | MEVD17, N63TU, S55, S63TU, MSD85 | 9 to 11 |
| N52 / N51 / N46 / N45 / S65 | MSV70/80/90, ME17, MEV17, MSS70 | 10 to 12 |

The full list is in the [ECU inventory](profiles/ef/inventario.csv) and the
[signal coverage](profiles/ef/coverage.json). Each [profile](profiles/ef) is a readable text file:
jobs, byte positions and scales. A profile placed in the app's data folder overrides the built-in one
for an exact ECU identity.

Cylinder corrections are the smooth-running quantity correction per physical cylinder, in mg per
stroke with sign, as INPA and ISTA show them.

## CSV log

With CSV logging on, every value the profile provides is written to a session file, and **Export logs
to USB** copies the sessions to `CFW_DATA/n57-monitor/` on the stick. Columns: `time_ms,signal,value,unit,source,quality`.
`signal` is the index below; an empty value with quality 0 means no valid reading at that moment.
Rows with `error` in place of the signal say why the engine did not give a value: `NRC` and the code of its refusal,
`no reply`, `bad reply` or `failed`, followed by the request.

While the log is on, rows with `lat`, `lon` and `speed` in place of the signal give the position of the car in degrees and its
speed in km/h, as the CIC reports them.

> **The log contains where the car has been.** Before sharing one, for example in an issue, remove the position: the analyzer
> has the button **Download CSV without position**.

The [CSV analyzer](https://josemalm32.github.io/cic-live-monitor/analyzer.html) opens these files in the browser, without
uploading them: charts, map, acceleration runs and a report of unusual values. The map loads its images from OpenStreetMap,
which therefore sees the area of the route.

| Index | Value | Index | Value |
| --- | --- | --- | --- |
| 0 | RPM | 18 | Distance since regeneration |
| 1 | Coolant | 19 | Accelerator pedal |
| 2 | Oil | 20 to 25 | Cylinder corrections 1 to 6 |
| 3 | Intake manifold absolute pressure | 26 | Ignition advance |
| 4 | Atmospheric pressure | 27, 28 | Lambda bank 1, bank 2 |
| 5 | Engine torque | 29 | Throttle |
| 6 | Boost target (absolute) | 30 | Wastegate |
| 7, 8 | Rail pressure, rail target | 31 | Low-pressure fuel |
| 9 | Intake air temperature | 32 | Boost (relative, derived) |
| 10 | Air mass flow | 33 | Estimated power (derived) |
| 11 | Injection quantity | 34 | DPF pressure drop, filtered (CSV only) |
| 12, 13 | Exhaust temperature, DPF inlet temperature | 35 | DPF pressure drop, uncorrected (CSV only) |
| 14 | DPF pressure drop (corrected, as INPA/ISTA) | | |
| 15, 16 | Soot mass, ash mass | | |
| 17 | Regeneration active | | |

Values 34 and 35 are read only while logging and never appear on screen. Pressures are in hPa
(1 hPa = 1 mbar).

## Installation

Needs [CFW](https://github.com/josemalm32/cic-plugin-framework) 0.12.0 or later and `REMOTE_HMI` active.

1. Download the release ZIP that has CFW and Live Monitor, and extract it to the root of a FAT32 USB stick.
2. Insert the stick with the CIC running. It installs or updates both, and restarts the CIC if something changed.
3. If CFW is already installed, the ZIP of the app alone is enough: extract it to the stick, open
   **Settings > CFW > Install and manage apps** and install **BMW CIC Live Monitor**.
4. Open **Vehicle information > BMW CIC Live Monitor**.

## iDrive controls

| Action | Control |
| --- | --- |
| Change page | Move left or right, or turn |
| Change the Driving layout | Move up or down on the Driving page |
| Browse values | Move up or down on the other pages |
| Open a value in detail (peak, source) | Press |
| Assign a value to a chart slot | In detail: left picks the slot, right assigns |
| Close a detail or exit | Back |

**Settings**: power in kW or PS, CSV logging, export logs to USB, reset session peaks, personal coolant,
oil and boost alerts, primary or secondary ECU on dual-controller engines, Driving layout,
import screens from USB and back to the standard screens.

## How it works

<p align="center"><img src="docs/images/moip-route.svg" width="90%" alt="Route from the monitor through the CIC diagnosis service to the engine ECU"></p>

The monitor talks to the engine ECU through CFW's shared diagnosis service, which uses the CIC's own
diagnosis route over the car's buses and serves every app through one connection. KWP engine ECUs are
identified with `1A 80`, UDS engine ECUs with `22 F150`. It reads only the values on screen, so the
visible page refreshes as fast as the ECU answers. The app runs in a process of its
own, apart from the BMW interface, and draws with the LVGL of CFW.

More detail:

- [Architecture](docs/architecture.md): threads, messages, data model, rendering
- [Diagnosis and profiles](docs/diagnosis.md): route, jobs, profile format, generating profiles
- [The screens file](docs/screens.md): format of your own pages and lists
- [Building and packaging](docs/building.md)
- [Changelog](docs/CHANGELOG.md)

## License

The original software is available under the [PolyForm Noncommercial License 1.0.0](LICENSE.md).
You may use, modify and share it for noncommercial purposes under those terms.
For commercial use, including sales, paid installations and bundling with a paid product
or service, contact [josemalm32](https://github.com/josemalm32) for a separate license.

See [NOTICE.md](NOTICE.md) for the required attribution and third-party terms.
