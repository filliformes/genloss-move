# GenLoss (Schwung audio_fx, id `genloss`)

## Layout
- `design-spec.md`: what the effect does and why.
- `src/engine/genloss.{c,h}`: host-independent engine. The `GL_PARAMS` table in the header is the only source of parameter keys, ranges, defaults and enum names.
- `src/engine/presets.h`: the 13 factory presets, one value per `GL_PARAMS` row. Wide Drift and Ambient Noise were made by ear: do not retune them.
- `src/dsp/genloss.c`: thin Schwung adapter (audio_fx_api_v2). `ui_tables.h` is generated.
- `scripts/gen_ui.py`: writes `module.json`, `src/module.json`, `src/dsp/ui_tables.h`; pages, short names and units are defined there.
- `src/help.json`: on-device help, lines of 20 characters at most, ASCII.
- `tests/`: `adapter.c` + `check_ui.py` (adapter), `probe.c` and `fuzz.c` (engine), run by `run.sh`; `device.c` (checks and times the built `.so`, cross-compile it with the engine and `-ldl`) and `live.py` (loads it in Master FX slot 4 of a running Schwung), both for the Move itself; `design-probe/` holds the design measurements.

## Build and tests
`python -I scripts/gen_ui.py --check`, `tests/run.sh`, `scripts/build.sh`, `scripts/install.sh`.

## Rules
- Keys, enum order and preset names are append-only once released. The parameters are in page order: two pages of 8 knobs, then Settings. Never edit generated files by hand.
- The engine has no host code.
- Every coefficient carries its time constant and sample rate in a comment.
- No malloc, lock, file or log in process_block, set_param, get_param.
- No pedal or brand name in module.json or help.json.
- Audio FX binary is `genloss.so`. Never install by copying over a loaded .so.
- Keep the GreasyCratez notice in `LICENSE`.

## Status
v0.1.0, first release, runs on the Move (numbers in `design-spec.md`). Most presets not yet judged by ear.
