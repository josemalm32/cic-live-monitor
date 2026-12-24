# Validation status

The USB ZIP contains 90 separate `.profile` files in `plugins/n57-monitor/`. The 85 E/F definitions are also embedded. The extra D71N47A0 and MSV70 variants use a `candidate-` prefix to prevent filename collisions. External telemetry overrides still require an exact identity match.

The D73N57B0 dde.profile includes the original 1A80 response. Its measurement definitions were checked offline. Published profiles use `verified 1`. Built-ins require a matching ECU selector. External telemetry overrides still require the exact identity. The v1 identification probe has no telemetry jobs. Vehicle validation remains pending.


## 0.4.0 profile coverage

The host suite selects 85 profiles across 182 ECU identifiers and checks the address,
protocol and signal masks. The LVGL host test draws the Driving page of every profile in
its four layouts at 800 and 1280 pixels. Both SH4 packages include the same live-data definitions.

To rebuild the catalog, prepare the pinned EdiabasLib reference and place the
BMW Diagnostics checkout next to this repository. The generator reads local PRGs
from the EDIABAS ECU and EnglishEcu directories.

```powershell
dotnet build tools/Batch.csproj -p:BaseIntermediateOutputPath=../out/batchobj/
python tools/generate_ef.py
python tools/package_ef.py
python tools/engines.py
python -m unittest discover -s tests
```

The offline replay exercises 931 signal mappings with 7,382 inputs, including
out-of-range values. The exported catalog contains the selector and read definitions.
Vehicle identities, PRGs and fault tables remain local.

Three levels of evidence, never mixed: **host** (PC tests and renders), **build** (SH4 ELF and package
checks) and **car** (E90). Emulated QNX is listed separately when it was used. Only the car level proves
behaviour in the vehicle.

| Area | Host | Build | Car |
|---|---|---|---|
| Model, TTL, derived values (boost, power) | pass | n/a | pending |
| IPC protocol, commands, snapshots | pass | n/a | pending |
| Profile v1/v2/v3 parser, decoding vs EdiabasLib (26 signals, 224 comparisons) | pass | n/a | pending |
| Fault list and detail (`18 02`, `17`) vs EdiabasLib synthetic answers (4A5E, 4A5F, 40E9) | pass | n/a | pending |
| Shared diagnosis service of CFW 0.11.0 in front of a simulated car (Linux): identification, reads, faults, reconnection | pass | pass | pending |
| Refresh against 0.5.10 on the same simulated diesel: pages equal within 2 %; CSV log 8 % fewer values at 100 ms per reply, 19 % at 40 ms | measured | n/a | pending |
| Refused direct reads: F303 fallback, one job disabled, session kept (simulated F10) | pass | n/a | pending |
| Refused or unanswered F303 blocks: direct read, value in the CSV, reason in the CSV (simulated N55 MEVD172Y) | pass | n/a | pending |
| Missed, late and failed replies: session kept, values never mixed, reconnection without blanking (simulated E92 N55) | pass | n/a | pending |
| Several values per request: `2C F0`, `F303` and `2C 10`, smaller groups when refused (simulated N55, F10, E90) | pass | n/a | pending |
| DDE identification `1A 80` over MOIP 06/F7 | n/a | n/a | **answered, 2026-12-20** |
| KWP `2C F0` reads: short and echoed answers | pass | n/a | pending (failed on an E92 N55 with 0.5.5) |
| Live values `2C 10` | n/a | n/a | pending |
| Six LVGL pages at 1280x480 and 800x480 | pass | n/a | pending |
| Static LVGL renderer, no shared LVGL dependency | n/a | pass | pending (shared LVGL showed a white screen) |
| Supervisor, orphan handling, fast focus changes (Linux) | pass | n/a | pending |
| Package: closed file list, receipt, hashes, SH4 ELFs | n/a | pass | n/a |
| Spanish / English from RHMI model 238 | pass (simulated packets) | n/a | pending (format and live change) |
| Cold start with late capabilities (`init` with caps=0) | pass | n/a | fixed after car run 2026-12-20, re-test pending |
| Overlay recovery after renderer death | pass | n/a | pending |
| PDC and MENU focus hand-over | n/a | n/a | pending |
| 30 minute stability (FPS, CPU, RSS, cadence) | n/a | n/a | pending |
| QNX emulated run | n/a | n/a | not done (IDEmu console port unreachable) |

## Targets, not guarantees

Refresh period 33 ms (at most 30 FPS; the real rate is in the `perf:` log), fast signals up to 10 Hz, temperatures at 1 Hz, DPF every 5 s. Neither the build nor an
emulator guarantees them. The first car check is done parked; driving checks need a passenger.

## Car checklist

1. Cold start from the menu: the page opens and the overlay appears (white background was the 0.3.2 and
   earlier failure).
2. Identification: status shows the DDE identity, not "DDE sin identificar".
3. Live values on every page against INPA or ISTA, at idle and under load.
4. Fault list, detail and close; no write service ever appears in the trace.
5. Back and Menu leave cleanly; PDC takes over and gives the screen back.
6. Language: Spanish and English, and switching while open.
7. CSV logging and export to USB.
8. 30 minutes, stable.

## Known open points

- Late arrival of `mmi.language` and its exact format.
- Concurrency with BMW's own use of MOIP testers F7 and FA.
- Scales of the signals read from `MESSWERTETAB` (injection, soot, ash, pedal, corrections) are derived from the PRG table and untested against a reference tool.
