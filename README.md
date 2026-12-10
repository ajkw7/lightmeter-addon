# LightmeterAddon

128×64 LVGL UI for a handheld or camera-mounted 35mm film light meter, ported from wxWidgets.

## Quick Start

```sh
cmake --preset x64-debug
cmake --build out/build/x64-debug
```

Opens a pixel-exact 128×64 Windows GDI window; use arrow keys to navigate/edit and Enter to activate/toggle.

## Screens

| Screen | Purpose | Behaviour |
| --- | --- | --- |
| **S1** (Main) | Primary exposure | Set `ISO` (Enter toggles green `A` Auto-ISO, preferring ISO 100 and raising only as needed for f/8 at 1/60s) and `Cmp`. Enter on `f/` or `Spd` cycles aperture-locked (yellow) -> shutter-locked (yellow) -> `PROG` (green, anchors near 1/60s and adapts at lens limits). Only the yellow locked field or manual ISO responds to Up/Down. Uses 24px rows + 16px bottom strip. |
| **S2** (Colorimeter) | White balance / CCT | Reads `Col.Temp.` and draws a colour swatch, L\*u\*v\*/RGB values, and warm–cool gradient marker via `disp_panel_draw_colorimeter()`, `lm_cct_to_rgb()`, and `lm_cct_to_uv()`. |
| **C1** (Spot) | Single spot reading | Displays `EV` (`disp_panel_set_ev_val()`). |
| **A1** (Average) | Dual-spot average | Averages Low/High spot readings (`L`/`H` via `..._ev_val1/2()`) and shows their delta. |
| **Z1** (Zone) | Zone System | Places shadow reading `1EV` (shared with A1's `L`) two stops down at Zone III while displaying highlight `2EV` (`H`) for reference. |
| **F1 / F2** (Flash) | Flash metering | Two pages for one flash reading using `meterEv100` (`EV`, shared with S1) and Up/Down-editable flash:ambient ratio `R` (1, 2, 4, 8..., converted to stops via `log2()`). F2 adds pulse duration readouts (`t.1` >10% peak, `t.5` >50% peak, and non-positive delta `t.5 - t.1`). |

- On C1–F2, `P` toggles aperture/shutter display priority (yellow), and Enter on sensor fields (`EV`, `L`/`H`, `1EV`/`2EV`, `1t`/`2t`) simulates a bounded random-walk reading.
- All five shooting screens show a blinking stop-error arrow (`OVR`/`UDR` on overflow) and a center roll indicator (`disp_panel_set_roll_deg()`, Up/Down in desktop mode except on F1 `R`, auto-rotating for portrait grip past ±45°).

## Hardware Integration

- Call `disp_panel_set_meter_ev100()` and the matching `disp_panel_set_*()` setters from ADC/I2C callbacks to feed real sensor data and trigger recomputation/redraw.
- On S2, real hardware measures RGB/XYZ and calls `disp_panel_set_ls_val()`, `_us_val()`, `_vs_val()`, `_r_val()`, `_g_val()`, `_b_val()`, and `_ct_val()` independently (desktop simulation `disp_panel_take_color_reading()` derives them from one colour temperature).
- Replace the Windows driver in `main_app.cpp` with board display and `lv_indev_create()` (`LV_INDEV_TYPE_KEYPAD`) drivers.

## Layout

- `disp_panel.cpp/h` — menu/button layout tables, rendering, navigation, and `disp_panel_recompute()` exposure solver.
- `light_meter.cpp/h` — standalone EV, aperture, shutter, and option-table math (no UI dependency).
- `input_handler.cpp/h` — maps LVGL keypad arrow/Enter events to navigation and value editing.
- `top_frame.cpp/h` — connects screen, panel, and input handler.
- `main_app.cpp` — desktop entry point using LVGL's built-in 1:1 Windows GDI display/keyboard driver (no meter hardware needed).

## Command-line exposure calculator

The same exposure math is available without the display. Build the `LightmeterCLI` target, then pass either lux or an EV100 reading:

```sh
cmake --build out/build/x64-debug --target LightmeterCLI
out/build/x64-debug/LightmeterCLI.exe --lux 500 --iso 100 --aperture 5.6
out/build/x64-debug/LightmeterCLI.exe --ev 12 --iso 400 --shutter 1/125s --json
```

By default it solves shutter time from the metered value and aperture. Passing `--shutter` solves the aperture instead. `--compensation` accepts positive or negative stops, and `--json` emits machine-readable results.
