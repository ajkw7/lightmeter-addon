# LightmeterAddon

128×64 RGB565 UI and exposure solver for a 35mm film light meter, with a Windows GDI desktop simulator and CLI calculator (C++).

## Quick start

```sh
cmake --preset x64-debug
cmake --build out/build/x64-debug
```

Command line calculator:

```sh
cmake --build out/build/x64-debug --target LightmeterCLI
out/build/x64-debug/LightmeterCLI.exe --lux 500 --iso 100 --aperture 5.6
out/build/x64-debug/LightmeterCLI.exe --ev 12 --iso 400 --shutter 1/125s --json
```

The CLI also shows the nearest marked stop for the setting it solved, with how much more (`+`) or less (`-`) light that gives.

## Long exposures

`--film hp5` adds the time corrected for reciprocity failure next to the metered time (`--list-films` shows the films and the datasheet behind each). For any other film, give an exponent: `--reciprocity-exponent 1.3` uses corrected = metered^1.3 above 1 s. Below the film's threshold nothing is corrected, and past the end of a Kodak or Fujifilm table the corrected time is `unknown` rather than guessed. Between table points the time is interpolated. Kodak pairs its Tri-X times with less development (10, 20 and 30 % less at 1, 10 and 100 s). The panel does not show the correction.

```sh
out/build/x64-debug/LightmeterCLI.exe --ev 0 --aperture 4 --film hp5
```

## Compensation

`+1` gives one stop more light, as on a camera. To make it one stop less, press Enter on `Cmp` (its triangle then points down), or pass `--compensation-means less` to the CLI. The panel starts with more light each time.

## Screens

`S2` colorimeter (CCT/L\*u\*v\*/RGB; L\*u\*v\* also need the spot EV read on `C1`), `C1` spot EV, `A1` dual-spot average, `Z1` Zone System, `F1`/`F2` flash ratio and pulse duration. All but `S2` also carry the exposure controls: `ISO` (Enter for Auto-ISO), `f/`, `Spd` (Enter cycles aperture lock, shutter lock and `PROG`) and `Cmp`.

## Sensors

Readings come from the `lm_sensor_t` (`sensor.h`) attached with `disp_panel_set_sensor()`. Whatever has not been read shows `--`, and so do the settings that depend on it. The desktop simulator attaches made-up readings (`sim_sensor`), which every screen marks `SIM`. There is no hardware driver yet: a target supplies its own `lm_sensor_t`.

## Layout

- `gfx_fb` — 128×64 RGB565 framebuffer & 8×8 font
- `disp_panel` — layout, rendering, solver
- `light_meter` — EV math
- `reciprocity` — film data and long-exposure correction
- `input_handler`
- `top_frame`
- `sensor.h` — sensor interface
- `sim_sensor` — simulated readings, not in the core library
- `stop_tables.h` — marked stops
- `main_app` — Win32 simulator
- `tests/lightmeter_tests.cpp`

## Testing

```sh
ctest --test-dir out/build/x64-debug --output-on-failure
```

## License

Apache-2.0. See [LICENSE](LICENSE) and [NOTICE](NOTICE).
