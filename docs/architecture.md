# Architecture

## Boundaries

Live Monitor is an isolated CFW app (`type=app`, one `app.so`, framework ABI 7) in the **Vehicle information** section. CFW runs
it in a process of its own and gives it everything it uses: the BMW lists, keys, LVGL screen, files, a background job and the
car. It links no library and uses no QNX header. There is no link with Android Auto.

| Part | Thread | Contains |
|---|---|---|
| `src/main.c` | app | entry menu, BMW pages, graphic view, engine session |
| `src/bmw.c`, `src/ui.c` | app | rows of the BMW lists; LVGL pages |
| `src/client.c` | app | applies the messages of the collector and sends commands |
| `src/screens.c` | app | reads and checks the screens file; no files, no LVGL |
| `src/screens_ui.h` | app | draws the pages of that file, part of `src/ui.c` |
| `src/place.c` | both | position and speed: from CFW to a message, and from it to the log |
| `src/link.c` | both | the two message queues |
| `src/collector.c` | job | profile, ECU jobs, CSV log |
| `src/transport.c`, `src/car.c` | job | read-only gate; requests to CFW's shared diagnosis service |
| `src/storage.c` | both | settings (app), CSV logs and export (job) |

## Lifecycle

- The entry opens the menu of views. Nothing is sent to the car until a view opens.
- The first view starts the collector as a CFW job. Both views share one model, so changing from one to the other keeps the values.
- While no view is in front (menu, camera, PDC, another BMW page) nothing is read, except a CSV log in progress. After 20 s the
  collector ends; the next view starts it again.
- Back leaves the graphic view and returns to the menu. The screen belongs to CFW, which takes it away for the camera and PDC.
- If the app fails, CFW ends its process and gives the screen back. The BMW interface is not affected.

## BMW lists

The rows below **Graphic view** open the list screen of CFW (`cfw_hmi_screen`).

- `src/bmw.c` turns the model into rows and applies a press. It makes no CFW call and does no I/O.
- `src/main.c` builds the rows every 500 ms and sends them only when they differ from the painted ones.
- A press refers to the rows that were painted, not to the current ones.
- `settings.ini` is written by the app thread when a setting changes.

## Messages

The app thread and the collector share no data. They exchange ASCII messages under 192 bytes through two queues of 64 in
memory, one per direction (`src/link.c`). A full queue refuses the message; nobody waits.

Protocol version `N57/1`:

```text
N57/1 S <signal_id> <value_base_units> <monotonic_ms_u32> <source>
N57/1 X <signal_id>
N57/1 P <rpm> <torque> <timestamp> <source>
N57/1 T <status>
N57/1 I <identification_hex>
N57/1 PAGE <page> <needed_mask_hex64> <bank>
N57/1 CAP <available_mask_hex64> <bank> <identity>
N57/1 POS <lat_2^32> <lon_2^32>
N57/1 SPEED <km_h>
N57/1 C <id> LOG <0|1>
N57/1 C <id> EXPORT
N57/1 A <id>
```

- Both sides use the monotonic clock of CFW with u32 subtraction, so wrap-around is safe.
- `DEMO` samples are rejected in real mode and vice versa. NaN, infinity, impossible ranges, long
  fields, embedded NUL and extra fields are rejected.
- `P` carries RPM and torque from the same ECU answer. Both values are validated before the model
  changes, so estimated power is always computed from one acquisition.
- `POS` and `SPEED` go to the collector only while the CSV log is on. The log writes them while they are under 5 s old.
- A page of the user is announced as the Engine page, with the mask of its own signals.
- Snapshots use a persistent cursor and repair values, metadata and results after a full queue.
- Commands are retried until `A` (ACK) and de-duplicated by id, so side effects such as export are not
  repeated. The visible page is re-announced periodically.

## Data model

34 signals (`enum N57Signal` in `include/n57/core.h`): 26 diesel and common values, 6 petrol values
(ignition advance, lambda bank 1 and 2, throttle, wastegate duty, low-pressure fuel) and two derived
values (relative boost, estimated power). Signal sets travel as 64-bit masks (`N57Mask`). Each signal has
a range and a time-to-live. A sample
is `VALID`, `MISSING` or `REJECTED`; a value older than its TTL is shown as unavailable. Relative boost
is absolute manifold pressure minus barometric pressure; estimated power derives from RPM and torque
with the same timestamp and source. History keeps 301 points (five minutes at 1 Hz) for the charts.

## Scheduling

The collector keeps one request in flight and **reads only what is on screen**. The view sends the page and a
mask of the signals it needs (`n57_needed`): the cards of the visible page, the three chart favorites, the signals
behind any personal alert limit that is set, and the inputs of derived values (boost needs manifold and barometric
pressure, power needs RPM and torque). Settings requests nothing. A job none of whose signals is needed
is skipped. With the CSV log on, every signal is read so the log is complete. Fast values are read
every 100 ms, temperatures every second and DPF values every 5 s; due jobs run back to back. One query
has a global 2 s deadline and at most 32 frames of 512 bytes. Repeated loss forces a re-identification
before the next job.

## Rendering

The app draws on the LVGL display of CFW, which has the size of the CIC overlay (1280x480 or 800x480).

- **Refresh period**: the LVGL refresh timer runs every 33 ms (at most 30 frames per second) and widgets
  are updated at the same rate. The frame rate reached on the CIC is in the `perf:` log line.
- **Direct mode**: LVGL draws straight into the frame that CFW presents, without an intermediate buffer or copy.
- **Partial repaint**: pages are rebuilt only when their content changes (page, layout, units, language,
  ECU). Values, needles, shift lights and bars repaint only their own area.
- **Gliding needles**: gauge needles ease toward each new sample every frame. When the average frame
  takes longer than 40 ms they switch to jumping to each sample, and glide again below 25 ms.
- **Flat fills**: panels use solid colours; captions, values and accents are plain text and rectangles.
- Every five seconds the app logs `perf: fps draw max kpx easing` to the CFW plugin log.

The Driving page has four layouts (`N57_LAYOUTS`): gauges, digital, bars and minimal. Up/down on the
Driving page or the Settings row switch them; the choice is stored in `settings.ini` (version 3). `n57_drive_signals()` picks up to six
signals the engine has, for the layouts and for the reads.

## Screens of the user

`N57Model.screens` points to the accepted file, or is NULL. Graphic pages are numbered from `N57_PAGES` and lists from
`N57_USER_LIST`, so the standard pages keep their numbers and their code. The import parses the whole file before it replaces the
copy in `CFW_DATA`. One value per second of every signal is kept while the graphic view is open, for the charts of these pages.

## Web

`web/` is a static site without a build step: the screen editor, the CSV analyzer and a home page.

- `web/wasm/` is `ui.c`, `screens.c` and `core.c` with the pinned LVGL, built with Emscripten by `tools/build_web.py`.
  `build.json` has the hash of the sources, and a test fails when they no longer match.
- Another test draws the same pages here and in WebAssembly and compares every pixel.
- `web/editor/`: `state.js` holds the design and its undo history, `stage.js` the screen, `library.js` the values, `inspector.js`
  the properties, `dialogs.js` the engine, the gallery and the way to the car, and `designs.js` lays out the ready-made pages.
- The editor reads and writes the file in JavaScript, but only the C parser decides whether it is valid.
- The analyzer reads the files in a Worker. Its content policy allows no connection except the map tiles.

## Failure behaviour

| Event | Result |
|---|---|
| Group of values refused, or unanswered twice | Session kept; half as many values per request while this ECU answers |
| Value out of range | Only that value is discarded |
| Reply missed | Session kept; the shared service has the ECU identify itself before the next read, which discards late replies |
| Another app defined the block of values | The block is defined again, no wrong value is shown |
| Shared diagnosis service missing | No value is read; the status says that the service is not available |
| Link lost or three failed reads in a row | Session closed, ECU identified again before the next job; the last values stay until they expire |
| Preparation step of a job fails | The read is not sent |
| Screens file with an error | Nothing changes; Settings shows the line and the reason |
| Position or speed missing or not understood | Its rows are left out of the log |
| Profile unverified or identity mismatch | No engine value is read |
| App fails or stops answering | CFW ends its process and gives the screen back |

## Dependency on CFW

Generic code and its tests live in `cic-plugin-framework`. This repository pins one revision of the
public SDK in `dependencies.lock.json` and holds no submodule or patch of the framework; the shared diagnosis service in
`third_party/cfw-diag` is a pinned copy for the tests. Without a
compatible CFW the app does not open. The build reads only the public headers.

CFW provides LVGL, the screen and every service of the app. The build rejects an `app.so` that asks for a library or for a
function outside the ones CFW gives.

The app changes nothing in flash and nothing in Android Auto.
