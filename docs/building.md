# Building and packaging

Build and packaging never deploy to a USB stick or to the car. Copying the ZIP is a manual step.

## Requirements

- Python 3.10+, a host GCC for the tests.
- QNX 6.3 SH4 toolchain (`ntosh-*-3.3.5`, `QNX_HOST` / `QNX_TARGET`) for the car build.
- The public CFW SDK, pinned in `dependencies.lock.json`: revision, headers, contract and the LVGL source
  tree are all checked. For an extracted SDK pass `--static-lvgl <dir>` with `src`, `lvgl.h`,
  `lv_conf_template.h` and `LICENCE.txt` of the pinned LVGL 8.3.11 commit. The host SDK needs the library of
  its platform.

## Tests

```powershell
$env:CFW_SDK_DIR = (Resolve-Path ../cic-plugin-framework/out/sdk).Path
python -m unittest discover -s tests
python tools/build.py --host-test
```

| Group | Files |
|---|---|
| Model, scheduling, wire protocol | `test_core.c`, `test_control.c`, `test_timeline.py` |
| Profile and storage | `test_profile_storage.c`, `test_jobs.py`, `test_freeze.c` |
| Transport (simulated servers) | `test_moip.py`, `test_tas.py`, `test_transport_backend.*`, `test_diag.py` |
| UI and rendering (real LVGL, 1280x480 and 800x480) | `test_ui.c`, `test_host.py` |
| Processes (Linux only) | `test_linux_runtime.py` |
| Package and dependency gates | `test_build.py` |

POSIX-only tests are skipped on Windows. The UI test writes every page and layout to `out/preview/`
as PNG; the images in `docs/images` come from there.

## SH4 package

```powershell
python tools/build.py --sh4
python tools/verify_package.py out/bmw-cic-live-monitor-<version>-cfw.zip
```

`--sh4 --dev` builds the same package against a CFW SDK other than the locked revision (for example a
local framework checkout). The LVGL contract is still enforced and the receipt records
`cfw_sdk: unpinned-development`.

The ZIP holds the native adapter, `n57-collect`, `n57-render`, `n57-restore`, `plugin.ini`, the
dependency lock, the LVGL licence and a build receipt. LVGL 8.3.11 is linked into `n57-render`; the CFW
graphics library is still required at run time.

`verify_package.py` checks the closed file list, the receipt, hashes and the SH4 ELFs, and rejects dynamic
LVGL/UI dependencies and laboratory modes.

## Private package (with the DDE profile)

The PRG and the identity stay out of Git. Generate the local fault table first, then pass a verified
profile:

```powershell
python tools/dtc_catalog.py C:/EDIABAS/ECU/D73N57B0.prg private/diagnosis/dtc.h
python tools/build.py --sh4 --private-profile private/diagnosis/dde.profile
python tools/verify_package.py out/bmw-cic-live-monitor-<version>-private.zip
```

The private ZIP adds `dde.profile` and compiles the `D73N57B0` fault tables into the collector. Do not
distribute it. Both packages include the E/F live-data catalog.

## Production build rules

- Demo mode, V850 / node checks, passive MOST capture, identification probes and wire dumps are excluded
  from the production SH4 build (`N57_PRODUCTION`).
- The public package excludes EdiabasLib, PRGs, private profiles and test executables.
- The receipt revision equals the SDK lock, or is marked `unpinned-development`.

## Install in the car

Copy the ZIP contents to the CFW USB stick (`plugins/n57-monitor/`) and insert it. The CFW installer adds or updates the app; without it
on the stick, use **Settings > CFW > Install and manage apps**. The entry appears under **Vehicle information** (see the CFW
[menu entries guide](https://github.com/josemalm32/cic-plugin-framework/blob/main/docs/develop/menu-entries.md)).
