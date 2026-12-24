# Diagnosis: MOIP, KWP and profiles

BMW CIC Live Monitor reads the selected engine ECU (primary `12` or secondary `13`) from inside the CIC. It never
needs HSFZ, a cable or a laptop. Everything is **read-only**.

<p align="center"><img src="images/moip-route.svg" width="95%" alt="Route from the collector through the MOIP service and the JBE gateway to the DDE"></p>

## Route

The collector asks CFW's shared diagnosis service (`cfwdiagd`, `127.0.0.1:10210`). The service owns the only
connection to the CIC's MOIP service (`127.0.0.1:10200`), registers as a diagnosis model and sends requests as FktID
`0050`. It finds the tester that reaches the ECUs (FA first, then F7 and the others the CIC offers), queues the requests
of every app, leaves 10 ms between them and discards late replies. The JBE gateway forwards testers F7
and FA to PT-CAN, where the DDE answers.

The client is `src/shared.c`, attached to the generic `N57Session` through `N57TransportOps.query`. It uses CFW's
[`cicfw/diagc.h`](https://github.com/josemalm32/cic-plugin-framework/blob/main/docs/develop/moip-api.md#shared-service),
copied to `third_party/cfw-diag` and pinned in `dependencies.lock.json`.

A block of values (`2C F0`, `F303`) is cleared, defined and read in one call, with nothing in between. Later reads only send
the read. If another app defined that block meanwhile, the service answers NRC 31 and the collector defines it again.

Car evidence, E90 2009, N57, 2026-12-20:

| Tester | Result |
|---|---|
| F4 | JBE `00`, CAS `40`, KOMBI `60` answer in 30 to 160 ms. DDE, EGS `18`, DSC `29` do not answer |
| **F7, FA** | **DDE answers `1A 80` in about 100 ms** and rejects `22 F1 50` with NRC 12: it is a KWP2000 ECU |
| EF, EE, EC, DF | No answer, not even from the JBE |

So no gateway table or coding change is needed, only the right tester instance. The wire protocol is
documented in the CFW [MOIP API](https://github.com/josemalm32/cic-plugin-framework/blob/main/docs/moip-api.md).

## KWP jobs on the DDE

| Use | Request | Positive answer |
|---|---|---|
| Identity | `1A 80` | `5A 80 ...` (BMW reference 8510221) |
| Live value | `2C 10 <id16> [<id16>...]` | `6C 10 <data>` (the id is not repeated) |
| Fault list | `18 02 FF FF` | `58 NN {code16 status}*NN` |
| Fault detail | `17 <code16>` | `57 01 <code16> ...` |

`2C 10` only reads. Fault clearing, adaptations, coding, routines and forced regeneration are not
implemented and the guard `n57_request_allowed` refuses them before the wire. The guard accepts only:
`1A 80`, `2C 10`, `18 02`, `17`, UDS `22 <did>`, `19 02`, and the F303 define/clear pair used by the older
UDS profiles. Detail `17` is allowed only for an index of the last listed fault, and the answer must be
`57 01` with the requested code.

## Profile

The collector reads `dde.profile` from the persistent `data_dir` of CFW, outside the versioned binary
folder. A profile in the data directory has priority over the one packaged with the app. The profile is
selected after the DDE is identified and its requests and units are cross-checked.

Version 3 (current, KWP):

```text
N57PROFILE 3
name <profile name>
target 12
tester f7
verified 1
evidence <reference to the capture and unit check>
identity 5a80...            # full positive 1A 80 answer expected from this car
job <n> <NAME> 2C10<ids> 6C10
value <signal> <job> <offset> <width> <little> <signed> <scale> <add>
bit   <signal> <job> <offset> <width> <mask_hex>
dtc 1802FFFF 5802
```

- Offsets count from the start of the answer (`6C 10` are bytes 0 and 1).
- Decoding: `raw * scale + add`, then the physical range of the signal (see `include/n57/core.h`).
- `bit` extracts one bit of a big-endian integer as 0/1. A zero mask, several bits or a mask outside the
  width is rejected. Regeneration active uses this on the mode word.
- A job may feed several signals; they share one timestamp. At most 26 jobs and results.
- Duplicate lines, unknown fields, repeated signals and any write service reject the **whole** profile.
- `verified 1` is a claim by whoever made the profile; the parser cannot certify it. That is why exact
  identity and evidence are also required, and why the file stays private until cross-checked.

Older versions still load: v1 (single `22 <did>` reads) and v2 (provenance with SHA-256 of the PRG,
EdiabasLib revision, F303 dynamic definitions with `step` lines). The profile in `profiles/` is a
static v1 identification candidate with `verified 1` and `evidence identification-only`; it is not telemetry.

The built-in catalog in `profiles/ef.inc` matches the ECU address, protocol and BMW
identifier before selecting live-data jobs. KWP uses the diagnostic index and variant,
UDS uses the F150 index. When F150
gets no answer, `22 F18C` (ECU serial) is requested and logged to show whether the route reaches the
ECU; it never verifies an identity. Unknown identifiers stop live polling. External profiles
require an exact identity match. Fault reads require a separate verified definition.

## Generating a profile

The PRG never goes into Git. Jobs are executed on the PC in EdiabasLib with a generic bench (no
adapter) and the tool deduces offset, width, order, sign, scale and add by altering response bytes.
Some jobs treat very small values separately (`STATUS_DIFFERENZDRUCK_CSF`), so scale is fitted with
large values.

```powershell
python tools/prepare_reference.py
python tools/kwp_catalog.py --prg C:/EDIABAS/ECU/D73N57B0.prg `
    --identity <1A80 answer from the car> --out private/diagnosis/dde.profile
python tools/dtc_catalog.py C:/EDIABAS/ECU/D73N57B0.prg private/diagnosis/dtc.h
```

`prepare_reference.py` pins EdiabasLib by Git blob hash (revision `568ce0e`, GPLv3, host tool only, never
linked into the SH4 binary). `tools/diag_catalog.py` does the same for the UDS candidate `D73N57A0`.

Signals covered by KWP, all 26 of the model:

- From `STATUS_*` jobs: RPM, coolant, oil, real and target boost, barometric pressure, real and target
  rail pressure, intake temperature, air mass, exhaust temperature before the catalyst and DPF, DPF
  differential pressure, regeneration active (bit 0x02 of the operating mode), distance since regeneration.
- Straight from the PRG's `MESSWERTETAB` (0.3.5): torque `ActMod_trq`, injection `InjCtl_qCurr`, soot
  `PFltLd_mSot`, ash `PFltLd_mAshOilEG`, accelerator pedal `APP_rFlt_mp` and the six cylinder corrections
  `FBC_qDvtCylPhys_01_*`.

RPM and torque are read together through `STATUS_BLOCK_LESEN` (`Epm_nEng` + `ActMod_trq`); they share one
answer and timestamp and feed the estimated power. The clutch torque layer is not used.

After you have the car's `1A 80` answer, regenerate with `--identity`, compare the signals against INPA
or ISTA, keep the capture in `evidence`, set `verified 1` and copy the file to the app's data directory.
The build neither installs nor packages it.

## E and F series catalog

`tools/generate_ef.py` builds the 85 built-in profiles from the PRGs in `C:/EDIABAS`. For every ECU of the
engine groups in `T_GRTB` it runs the jobs in EdiabasLib on the PC and fits each result the same way:

- `STATUS_MESSWERTE` and the per-signal `STATUS_*` jobs.
- KWP measurement tables (`MESSWERTETAB`) through `STATUS_MESSWERTBLOCK_LESEN` (`2C F0 02` define, `21 F0` read).
  The define and clear requests are accepted with `6C F0` alone or with the mode echoed.
- UDS tables (`SG_FUNKTIONEN`) through `STATUS_LESEN`, or `STATUS_BLOCK_LESEN` with dynamic block F303
  (`2C 03`, `2C 01`, `22 F303`) on Bosch DMEs such as MSD87, MEVD17, N55 and S55.

A direct `22 <did>` read that the ECU refuses with NRC 11, 12 or 31 is repeated through F303 (up to four bytes). A block F303 of one
value that is refused, or fails twice without ever working, is repeated as `22 <did>`. Each value changes its way once.
A job refused twice in a row is disabled until another ECU is identified; the session and the other values continue.

Petrol values come from the DME result names: `ZUENDWINKEL_ZYL1` / `ZUENDZEITPUNKT_ZYL1` (ignition),
`LAMBDA_BANK1/2` or `LAMBDA_ISTWERT_GRUPPE1/2` (lambda), `DROSSELKLAPPENWINKEL` (throttle),
`WASTEGATE_1_PWM` (wastegate) and `KRAFTSTOFF_NIEDERDRUCK` (low-pressure fuel).

```powershell
cd tools
python generate_ef.py     # private/series-ef: profiles + coverage.json
python package_ef.py      # replays every fitted sample through the C decoder
python engines.py         # profiles/ef.inc for the build
```

ECU selection matches address, protocol, diagnostic index and variant. On KWP, a newer diagnostic index of
a known variant uses the profile of the nearest lower index, as the EDIABAS group file does (MSD80 and
MSD81 list only index `0000`).

## Faults (DTC)

Reading is on demand: **Diagnosis > Read faults**. The collector runs `18 02 FF FF`, lists the codes and
the CFW UI shows the German PRG text or the Spanish/English table for common faults. Selecting a code runs
`17` for that code only. Reading is blocked in identify-only mode, with an unverified profile or without
a matching identity. DTC is an exclusive query for the collector.

## Timing and limits

Response and connection timeout 2 s, pending (`7F xx 78`) 5 s, total ceiling per exchange 15 s. A
timeout, a negative answer or an I/O error invalidates the connection and every signal; the collector
identifies the DDE again before it asks for another job.

## Transport history

The first route tried was HSFZ on the local port 6801 (the ENET gateway), then a Tester Assistant (`F0`)
carrier wrapping UDS in `31 01 0F 0B`. In the car only the HSFZ ACK ever arrived. Reverse engineering of
HmiMain showed that the stock router instance does not forward local testers to CAN. MOIP, the service the
CIC's own diagnosis clients use, did reach the ECUs; that is the transport in use since 0.3.0. The collector
picks the transport from the profile version: **v3 (KWP) uses MOIP**. Since 0.5.1 UDS identification
(v2) also uses MOIP. Since 0.6.0 both go through CFW's shared service. The HSFZ/Tester Assistant path in `src/transport.c` is kept for host tests.
