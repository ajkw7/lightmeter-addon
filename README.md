# LightmeterAddon

128×64 RGB565 UI and exposure solver for a 35mm film light meter, with a Windows GDI desktop simulator and CLI calculator (C++).

```sh
cmake --preset x64-debug
cmake --build out/build/x64-debug
ctest --test-dir out/build/x64-debug --output-on-failure
```

CLI calculator:

```sh
cmake --build out/build/x64-debug --target LightmeterCLI
out/build/x64-debug/LightmeterCLI.exe --lux 500 --iso 100 --aperture 5.6
out/build/x64-debug/LightmeterCLI.exe --ev 12 --iso 400 --shutter 1/125s --json
```

Screens: `S1` main exposure (`ISO`, Auto-ISO, `Cmp`, aperture/shutter lock, `PROG`), `S2` colorimeter (CCT/L\*u\*v\*/RGB), `C1` spot EV, `A1` dual-spot average, `Z1` Zone System, `F1`/`F2` flash ratio and pulse duration.

Layout: `gfx_fb` (128×64 RGB565 framebuffer & 8×8 font), `disp_panel` (layout, rendering, solver), `light_meter` (EV math), `input_handler`, `top_frame`, `main_app` (Win32 simulator), `tests/lightmeter_tests.cpp`.
