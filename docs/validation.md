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

Two levels of evidence, never mixed: **host** (PC tests, renders and a simulated car) and **build** (SH4 ELF and package
checks). Neither proves behaviour in a vehicle.

| Area | Host | Build |
|---|---|---|
| Model, TTL, derived values (boost, power) | pass | n/a |
| Messages, commands, snapshots | pass | n/a |
| Profile v1/v2/v3 parser, decoding vs EdiabasLib (26 signals, 224 comparisons) | pass | n/a |
| Fault list and detail (`18 02`, `17`) vs EdiabasLib synthetic answers (4A5E, 4A5F, 40E9) | pass | n/a |
| Menu, BMW pages, covered page, session kept and restarted, settings, graphic view | pass | n/a |
| Screens file: parser with limits, errors and random input (ASan and UBSan), import, refusal and return to the standard screens | pass | n/a |
| Pages of the screens file at 800 and 1280; standard pages identical, pixel by pixel, to 0.8.0 except Settings | pass | n/a |
| Web editor preview against the same pages drawn by the PC test, pixel by pixel | pass | n/a |
| Position and speed in the CSV log, from synthetic Parcels | pass | n/a |
| Shared diagnosis service of CFW in front of a simulated car: identification, reads, reconnection | pass | n/a |
| Refused, unanswered, missed and late replies: session kept, values never mixed, reason in the CSV | pass | n/a |
| Several values per request: `2C F0`, `F303` and `2C 10`, smaller groups when refused | pass | n/a |
| LVGL pages at 1280x480 and 800x480 | pass | n/a |
| Only functions and services that CFW gives to isolated apps | n/a | pass |
| Package: closed file list, receipt, hashes, SH4 ELF | n/a | pass |

DDE identification `1A 80` over MOIP 06/F7 was answered in an E90 on 2026-12-20.

## Targets, not guarantees

Refresh period 33 ms (at most 30 FPS; the real rate is in the `perf:` log), fast signals up to 10 Hz, temperatures at 1 Hz, DPF every 5 s. Neither the build nor an
emulator guarantees them. The first car check is done parked; driving checks need a passenger.

## Car checklist

1. Cold start from the menu: the page opens and the overlay appears .
2. Identification: status shows the DDE identity, not "DDE sin identificar".
3. Live values on every page against INPA or ISTA, at idle and under load.
4. Fault list, detail and close; no write service ever appears in the trace.
5. Back and Menu leave cleanly; PDC takes over and gives the screen back.
6. Language: Spanish and English, and switching while open.
7. CSV logging and export to USB.
8. 30 minutes, stable.

## Known open points

- Concurrency with BMW's own use of MOIP testers F7 and FA.
- Scales of the signals read from `MESSWERTETAB` (injection, soot, ash, pedal, corrections) are derived from the PRG table and untested against a reference tool.
