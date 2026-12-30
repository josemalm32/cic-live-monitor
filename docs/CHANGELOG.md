# Changelog

Versions follow `N57_VERSION` in `include/n57/core.h`.

## 0.9.7 - Battery voltage, boost on the F-series N54

- The battery voltage is read from the car. It was added in 0.9.4, but its request was dropped before it was sent (issue 54).
- N54 of the F series (MSD87): intake pressure and boost come from the manifold sensor (`4202`). The value used before (`4205`) stayed
  below the atmospheric pressure and went blank on throttle (issue 40).

## 0.9.6 - Speed in the CSV log

- The CSV log now has the speed of the car. The CIC sends it as a number in tenths of km/h, and the app expected another format, so
  the `speed` rows were missing.

## 0.9.5 - Lambda on diesels

- Lambda measured before the particulate filter, on 26 diesel ECUs (M47, M57, M67, N47, N57, B37 and B47 whose BMW table has it): on
  the DPF page, in the CSV log and as `lambda1` in the screens file. Above 16, as with the throttle closed, no value is shown (issue 50).

## 0.9.4 - Units and battery voltage

- **Units** in Settings: as set in the car, metric or US. As set in the car follows the BMW settings for temperature (°C, °F),
  pressure (bar, kPa, psi) and distance (km, miles; with miles the torque is in lb-ft). It applies to the lists, the graphic view,
  the dials, the alerts and the pages of the screens file. The CSV log stays in metric units.
- Power can also be shown in hp.
- Battery voltage as the engine ECU measures it, for 84 of the 85 engine ECUs: on the Engine page, in the CSV log and as `battery`
  in the screens file.
- The package no longer has `dde.profile`, made from one D73N57B0 car before the engine table existed. On that car it took the
  place of the built-in profile, so the oil temperature of 0.9.3 and the two DPF channels of the CSV log were missing.

## 0.9.3 - Oil temperature as in the instrument cluster

- On the M47, M57, M67, N47 and N57 diesels with DDE 6 or DDE 7, oil temperature is now the value the engine ECU sends to the
  instrument cluster. It used to come from the oil level sensor or from a separate sensor, several degrees off or wrong
  (issues 28 and 33).

## 0.9.2 - The CSV log goes on without the app in front

- The CSV log no longer stops 20 seconds after leaving the app, or when the camera, PDC or another page covers it for longer. It
  ends when it is turned off, or after 5 minutes without values from the engine, for example with the ignition off.
- The early end of the log was found by [@AdamOnDrive](https://github.com/AdamOnDrive).

## Screen editor - Redesign (web only)

- The editor starts with the engine, by its usual name (N47, N57, N54...), and a gallery of ready-made pages drawn with the values
  that engine gives.
- Values are chosen from a list with plain names and a search, by clicking or dragging. A full page makes room by itself, and
  elements change places when one is dragged onto another.
- The look of an element (dial, number, bar, chart, shift lights) can be changed afterwards. Colours, scale and colour zones start
  from usable values.
- **Take to the car** checks the design, saves it straight to the USB drive in Chrome and Edge, and shows the steps in the car.
- The file format is the same: designs made before open as they were.

## 0.9.1 - Without fault codes

- The Diagnostics page and the fault code list are gone, in both views and in the screen editor. BMW Diagnostics reads the fault
  codes of every control unit, the engine included.
- Settings shows which engine ECU was found, next to the choice of ECU.
- When the ECU stops answering the app shows Settings, and goes back to the first page as soon as it answers again.

## 0.9.0 - Your own screens

- The pages of the graphic view and the BMW lists can be designed in a web editor and imported from the USB drive with
  **Settings > Import screens from USB**. **Back to the standard screens** undoes it. Without a file nothing changes.
- The CSV log also has the position and speed of the car (`lat`, `lon` and `speed` rows).
- A CSV analyzer in the browser: charts, map, acceleration runs and a report. The files are not uploaded.

## 0.8.0 - Isolated app

- The app runs in a process of its own and no part of it is loaded in the BMW interface. A failure of the app no longer restarts
  the CIC. The renderer, the collector and the overlay recovery are now one `app.so` that CFW starts and watches.
- It is built with a free SH4 GCC and the CFW SDK, without the QNX SDK. LVGL is the one of CFW.
- The BMW pages and the graphic view share the values: changing from one to the other does not identify the engine again.
- **Export logs to USB** writes to `CFW_DATA/n57-monitor/` on the stick. Logs of earlier versions stay in
  `data/n57-monitor/logs/` of CFW and the app does not see them: export them before updating.
- Needs CFW 0.12.0.

## 0.7.2 - Intake pressure on the F-series N52

- N52 of the F series (MSV90): the intake pressure is read from the manifold sensor (`4202`). Before, the app asked for the
  pressure before the throttle (`4205`), which belongs to turbo engines, and the value stayed blank. Relative boost, which
  derives from it, was blank too.

## 0.7.1 - Blank values on F-series petrol engines

- A value that the ECU does not give through the dynamic block F303 is read directly (`22 <did>`). Before, only the opposite
  was tried and the value was turned off. It affects boost, manifold and atmospheric pressure, oil, ignition, lambda and
  throttle on Bosch petrol ECUs such as MEVD17, MSD87, MSV90, N55, S55, N63TU and S63TU.
- The CSV log says why a value is missing: `error` rows with the answer of the ECU and the request.

## 0.7.0 - The pages as BMW lists

- The entry opens a menu: **Graphic view** is the full-screen monitor of before. **Driving**, **Engine**, **DPF** or
  **Petrol**, **Fault codes** and **Settings** open the same data as normal lists of the CIC, without an overlay.
- The values refresh twice per second and the cursor stays where it is. Pressing a value shows the session peaks.
- Fault codes are read from the list; pressing one shows its conditions. Long lists are split in parts.
- Settings uses the check marks of BMW: power unit, personal warnings and their limits, second engine ECU and CSV log.
  They are shared with the graphic view.
- The OPTION key resets the peaks, exports the logs and turns the CSV log on or off.
- Going back to the menu keeps the engine connected for 20 seconds, so the next page opens with its values.
- Needs CFW 0.11.0; the BMW pages appear when CFW offers its list screen.

## 0.6.0 - Shared diagnosis

- The app reads the engine through the shared diagnosis service of CFW instead of a connection of its own, so BMW Alerts and
  BMW Diagnostics can run at the same time without disturbing it. The app on the screen goes first.
- A block of values is cleared, defined and read as one request that no other app can interrupt.
- The service finds the route to the engine and keeps it for the other apps.
- There is a pause of 10 ms between requests to the car. It is not noticeable on the pages; with the CSV log on, which reads
  without rest, fewer values per second are recorded.
- Needs CFW 0.11.0.

## 0.5.10 - RPM and power back, layouts on every engine

- The four Driving layouts work on every engine with a Driving page. They needed RPM, boost, power, torque, oil and
  coolant all at once; without one of them the page fell back to plain cards and changing the layout did nothing.
  Missing signals are replaced by others the engine has (manifold pressure, air flow, intake, throttle, ignition,
  accelerator, rail, exhaust) and the free space is shared out.
- RPM, torque and estimated power appear again when the ECU gives RPM and torque in one reply: the screen ignored that
  message. It affected 24 petrol profiles (MSD80, MSD85, MSD87, MSV80/90, MEVD17, N55, S55, S63) and, since reads are
  grouped, the diesels too.
- Estimated power no longer disappears when RPM and torque are read one after the other: up to 1 s apart is accepted,
  before 0.2 s. With the CSV log on it was never recorded.
- Without boost, the second dial shows coolant or oil temperature.
- N62 TU (`N62_TUE2`): ignition advance and throttle, taken from the reply that was already read. It adds the Petrol
  page. Oil temperature is not read: the ECU only gives it through service 30, which this app does not send.

## 0.5.9 - Several values per request

- The values on screen are read together, up to eight reads per request, so they refresh several times faster. It
  applies to KWP petrol (`2C F0`), UDS (`F303`) and KWP diesel (`2C 10`) engines.
- Each value is read alone once first. One the ECU does not have never joins a group. If the ECU refuses a group or does
  not answer it twice, groups are halved; the log states it as `values per request limited to`.
- A value out of range no longer counts as a connection failure. Three in a row closed the session.

## 0.5.8 - A missed reply does not blank the screen

- A reply that does not arrive in time no longer closes the diagnosis session. Before the next read the ECU is asked
  to identify itself, so a late reply is never taken for another value. The session is reopened after three failed
  reads in a row.
- The last values stay on screen until they expire while the connection is recovered.
- Registry notices of the CIC no longer end or prevent a session.
- The log states why a MOIP session could not be opened or was lost, and the MOST error code.

## 0.5.7 - Values refused or answered without the mode

- UDS diesels of the F series: when the ECU refuses a direct read (`22 <did>`, NRC 31), the same value is read
  through the dynamic block F303. It affects the accelerator, oil, torque, soot, ash and injector corrections.
- A value the ECU does not have is disabled on its own. It no longer closes the session, which made every other
  value blink.
- The answer NRC 31 to clearing a dynamic block that is not defined yet is not an error.
- The log states the diagnosis index of the ECU and the profile chosen.
- KWP petrol engines (MSD80, MSV70, MEVD17 and others that read through `2C F0`): the answer `6C F0`, without the
  mode, is accepted. It was taken as an error, which closed the session and left every value empty.
- The log keeps the raw reply when it does not match the request.

## 0.5.6 - Accelerator at full throttle

- The accelerator shows 100 % at full throttle. The rounded scale gave 100.007 % and the value was discarded, in
  16 engine profiles.
- The log keeps the raw reply of every discarded value.

## 0.5.5 - Stay open while the screen is being sent

- Fixes the app closing with *Service not responding* three to four seconds after opening. The graphics process
  reported only after drawing, and two full screens in a row took longer than the supervisor waited.
- The first screen is drawn once, already in the CIC language.

## 0.5.4 - Fast screen and reliable identification

- Only the areas that changed are sent to the display. Since 0.5.0 the whole screen was sent on every change,
  about one second each time, and it was sent all the time even with nothing new. The CPU load also kept the
  diagnosis service of the CIC from answering.
- The renderer always leaves at least half of the CPU free.
- Identification asks KWP and UDS in one session per diagnosis instance and keeps the instance that answered.
  A lost connection is repeated instead of starting a search of up to 40 s. The status line shows the instance
  being tried, or that the ECU does not answer.
- The log states why a MOIP session could not be opened.

## 0.5.3 - Fix the crash before the ECU is identified

- Fixes the graphics process closing about two seconds after opening the app, on every car, from 0.5.0 to
  0.5.2: the page shown until the ECU is identified had no status label.
- Diagnosis instances are tried in the order the CIC offers them. A CIC without F7 (F10) goes straight to FA,
  for KWP and UDS, and the instance that answered is tried first after a lost connection.

## 0.5.2 - Start on CFW older than the build SDK

- Fixes "Update CFW: missing graphics, keys or focus" on CFW versions before 0.9.1. The module compared the
  host structure with the full size in the build SDK; it now requires only the fields it uses.
- UDS identification also tries the other diagnosis instances the CIC offers after F7, FA and F4.
- The plugin log records the `06/xx` instances of the MOIP registry and every session that cannot be opened.

## 0.5.1 - UDS identification over MOIP

- UDS engine ECUs (F-series, e.g. D73N57E0) are identified over MOIP instead of the local HSFZ router,
  which does not reach the CAN buses. Testers F7, FA and F4 are tried in turn.
- `22 F150` binds the profile. When it gets no answer, `22 F18C` (ECU serial) is requested and logged to
  show whether the route reaches the ECU; the identity stays unverified.
- DDE6 (M57N2, EDC16: D60M57A0/D0, D62M57A0/B0) and D60M47A0, D63MM670/SM670: per-cylinder smooth-running
  quantity correction (`InjVlv_qFBCCyl`, KWP `2C10 177A..177F`, mg/stroke, signed) on the corrections page.
- CSV export: signals 34 (filtered DPF pressure drop, `Exh_pFltPPFltDiff`) and 35 (uncorrected,
  `Exh_pPFltDiff`) in hPa for DDE7.x. Read only while logging; not shown on screen.

## 0.5.0 - Racing look, layouts, petrol engines, faster rendering

**Look**
- Full-screen data: no header. ECU identity lives on the Diagnostics page; a status bar appears above the
  tabs only for alerts, missing data and on Diagnostics.
- Racing style: carbon black, white figures, red highlights and needles, square panels with a coloured
  top edge per value type, captions in capitals.
- Four Driving layouts: gauges, digital with shift lights, bars and minimal. Up/down on the Driving page
  or the Settings row switch them; the choice is saved (settings version 3).
- RPM shift lights: 24 segments filling green, yellow and red.

**Performance**
- LVGL refresh period 33 ms instead of the SDK default 66 ms; widgets updated at the same rate.
- LVGL direct mode: drawing goes straight into the presented frame, no intermediate buffer or copy.
- Flat fills instead of gradients; static LVGL built with `-O2` for SH4.
- Gauge needles glide between samples and repaint only their own area; gliding switches off while the
  average frame takes longer than 40 ms and back on below 25 ms.
- Collector runs due jobs back to back and sleeps only when idle.
- `perf:` line in the plugin log every 5 s (fps, render, present, update, pixels per frame).

**Engines**
- Six petrol values: ignition advance, lambda bank 1 and 2, throttle, wastegate duty, low-pressure fuel.
  Petrol engines show the **Petrol** page in place of DPF.
- 31 petrol profiles regenerated: MSD80/MSD81 (N54, N53) from 10 to 16 values; MSD87, MEVD17, N55, S55,
  N63TU and S63TU also gain oil temperature, manifold and barometric pressure.
- Profile generator reads Bosch UDS DMEs through `STATUS_BLOCK_LESEN` (dynamic block F303).
- KWP ECU selection uses the nearest lower diagnostic index of a known variant, as the EDIABAS group file
  does: N54 MSD80 and MSD81 with newer software are recognised.
- Signal sets are 64-bit masks (`N57Mask`, wire `%llx`); host tests build as C99.

**Build**
- `--sh4 --dev` also packages against a CFW SDK other than the locked revision; the receipt records
  `cfw_sdk: unpinned-development`. The LVGL contract is always enforced.

## 0.4.0 - BMW CIC Live Monitor

- Enable 85 built-in E/F profiles with automatic KWP and UDS selection.
- Add primary and secondary ECU selection in Settings.
- Adapt gauges, alerts, charts and DPF navigation to the selected ECU.
- Keep the CFW identifier and settings directory for upgrades.

- Add a batch EdiabasLib bench and native replay checks for unverified engine profiles.
- Decode B8 length headers on the bench. Validate the single-measurement KWP F0
  definition sequence, response prefixes and width before accepting a profile.

## 0.3.11

- Identify primary DME and DDE variants using BMW Diagnostics in the private build.
- Select verified read profiles by ECU and full identity. Allow direct KWP 22 reads.
- Filter pages, cards, favorites and alerts by available signals. Support explicit DPF absence.
- Add an offline KWP candidate generator. Candidate files remain outside releases.

## 0.3.10: read only what is on screen
- The collector reads only the signals on screen (page cards, chart favorites, alert limits and derived inputs); it
  reads everything only while the CSV log is on. New `N57/1 PAGE <page> <mask>` message and `n57_needed()`.
- SDK pin moved to `398716a` (CFW 0.8.8 runtime plus the diag library changes); LVGL contract and SDK headers unchanged.

## 0.3.9: production package
- LVGL is linked statically into `n57-render`; shared LVGL/UI dependencies are rejected by the verifier.
- Removed reference screens, V850 and node checks, and identification tools from the ZIP.
- SDK pin moved to `590789d`; LVGL contract unchanged.

## 0.3.8: localisation
- Native menu, LVGL pages, states and common faults in Spanish and English.
- Language follows `mmi.language` and is synchronised as `LANG es|en` with READY and ALIVE.

## 0.3.7: D73N57B0 faults
- KWP fault list `18 02 FF FF`; detail `17` limited to the last listed index, with verified profile and
  identity. The answer must be `57 01` with the requested code.
- Regeneration shown in hexadecimal.

## 0.3.6 to 0.3.4
- 0.3.6: values survive lost MOIP replies; KWP fault prefix fixed. `BENCH_RAW` replays a car response through the PRG oracle.
- 0.3.5: the KWP profile also reads `MESSWERTETAB` entries: torque, injection, soot, ash, pedal and cylinder corrections.
- 0.3.4: `dde.profile` is also loaded from the app folder.

## 0.3.3: static LVGL
- The shared LVGL rendered white in the car while the CFW demo (static LVGL) worked. `--static-lvgl` links
  LVGL into the renderer.

## 0.3.2: late capabilities
- With CFW 0.8.6 `init` arrives with `caps=0` and the capabilities come later; the worker is now created
  the first time they are present.

## 0.3.1: minimal menu
- The menu is a single "Open N57 Monitor" row plus a status line. Demo and test entries removed.

## 0.3.0: DDE over MOIP
- Car logs showed MOIP 06/F4 reaches JBE, CAS and KOMBI but not the DDE; tester F7 or FA reaches the DDE,
  which speaks KWP.
- New `src/moip.c` and `n57_session_open_moip`; profile v3 generated from `D73N57B0` with `tools/kwp_catalog.py`.

## 0.2.x: UDS over HSFZ and Tester Assistant (superseded)
- 0.2.0 to 0.2.1: UI on shared CFW LVGL, `n57-restore`, SDK pins.
- 0.2.3: Tester Assistant (`F0`) carrier over local HSFZ; no HSFZ route to CAN existed.
- 0.2.4 to 0.2.6: spawn wrapper keeps the supervisor PID, IPC directory moved from `/tmp` to `data_dir`,
  `present_rect` dirty-box rendering for speed.
- 0.2.8: logging through CFW (`host->log`, `spawn_logged`).
- 0.2.9 to 0.2.17: car diagnosis builds, passive MOST/TDA capture and local MOIP check (all removed in 0.3.x).
- 0.2.13: `menu=VehicleInformation` in `plugin.ini`.

## 0.1: first implementation
- Model, calculations, navigation, scheduler and wire protocol; six LVGL pages; CFW native module with four
  SH4 binaries; EdiabasLib as a host reference for 26 signals with 224 native comparisons; independent review
  fixes (PID inheritance, atomic RPM/torque pair, callback revocation before shutdown).
