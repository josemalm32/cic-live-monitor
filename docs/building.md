# Building and packaging

Build and packaging never deploy to a USB stick or to the car. Copying the ZIP is a manual step.

## Requirements

- Python 3.10+, a host GCC for the tests.
- Docker with the free SH4 GCC image of CFW (`docs/apps.md` of the CFW SDK tells how to get it). No QNX SDK is used.
- The public CFW SDK 0.12.0 or later, pinned in `dependencies.lock.json`: revision, headers and LVGL contract are checked. Give
  it with `CFW_SDK` or `--sdk`; the default is `../cic-plugin-framework/out/sdk`. The page tests also need the LVGL library of
  this computer in the SDK.

## Tests

```powershell
$env:CFW_SDK = (Resolve-Path ../cic-plugin-framework/out/sdk).Path
python -m unittest discover -s tests
python tools/build.py --host-test
```

| Group | Files |
|---|---|
| Model, scheduling, wire protocol | `test_core.c`, `test_control.c`, `test_timeline.py` |
| Profile and storage | `test_profile_storage.c`, `test_jobs.py`, `test_freeze.c` |
| Transport (simulated servers) | `test_moip.py`, `test_tas.py`, `test_transport_backend.*`, `test_diag.py` |
| UI and rendering (real LVGL, 1280x480 and 800x480) | `test_ui.c`, `test_host.py` |
| Menu, BMW pages, graphic view and engine session | `test_main.c` |
| Collector against a simulated car, through the shared service of CFW (Linux only) | `test_linux_runtime.py` |
| Screens file, position and speed | `test_screens.*`, `test_place.c` |
| Web: file format, analyzer, preview against the app (Node.js) | `test_web.py`, `tests/web/` |
| Package and dependency gates | `test_build.py` |

POSIX-only tests are skipped on Windows. The UI test writes every page and layout to `out/preview/`
as PNG; the images in `docs/images` come from there.

## Web

`web/` needs no build, except the preview of the editor. After a change in `src/ui.c`, `src/screens.c`, `src/core.c` or their
headers, or in the engine profiles, build it again (needs Docker):

```powershell
python tools/build_web.py
```

The first build downloads the pinned LVGL sources to `out/deps/`. To see the site, serve `web/` with any static server that gives
`.js` and `.mjs` as `text/javascript`. `.github/workflows/pages.yml` publishes it from `main`.

## SH4 package

```powershell
python tools/build.py
python tools/verify_package.py out/bmw-cic-live-monitor-<version>-cfw.zip
```

`--dev` accepts a CFW SDK other than the locked revision (for example a local framework checkout). The LVGL contract is still
enforced and the receipt records `cfw_sdk: unpinned-development`.

The ZIP holds `app.so`, `plugin.ini`, the engine profiles, the dependency lock, the LVGL licence and a build receipt.

`verify_package.py` checks the closed file list, the receipt, the hashes and that `app.so` is an SH4 library that asks for no
other, without laboratory modes.

## Private package (with the DDE profile)

The PRG and the identity stay out of Git. Generate the local fault table first, then pass a verified
profile:

```powershell
python tools/dtc_catalog.py C:/EDIABAS/ECU/D73N57B0.prg private/diagnosis/dtc.h
python tools/build.py --private-profile private/diagnosis/dde.profile
python tools/verify_package.py out/bmw-cic-live-monitor-<version>-private.zip
```

The private ZIP adds `dde.profile` and compiles the `D73N57B0` fault tables into the collector. Do not
distribute it. Both packages include the E/F live-data catalog.

## Production build rules

- Demo mode and the TCP transports of the bench tools are excluded from `app.so` (`N57_PRODUCTION`).
- `app.so` uses only the C library functions and services that CFW gives to isolated apps; the build checks it.
- The public package excludes EdiabasLib, PRGs, private profiles and test executables.
- The receipt revision equals the SDK lock, or is marked `unpinned-development`.

## Install in the car

Copy the ZIP contents to the CFW USB stick (`plugins/n57-monitor/`) and insert it. The CFW installer adds or updates the app; without it
on the stick, use **Settings > CFW > Install and manage apps**. The entry appears under **Vehicle information** (see the CFW
[menu entries guide](https://github.com/josemalm32/cic-plugin-framework/blob/main/docs/develop/menu-entries.md)).
