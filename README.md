# LightmeterAddon

A 128x64 LVGL UI for a handheld/on-camera light meter add-on for 35mm film
cameras, ported from an earlier wxWidgets prototype.

## Layout

- `disp_panel.cpp/h` - the panel widget: menu/button layout tables, drawing,
  selection/navigation, and `disp_panel_recompute()`, the exposure engine.
- `light_meter.cpp/h` - pure exposure math (EV/aperture/shutter equations,
  option-table parsing) with no UI dependencies.
- `input_handler.cpp/h` - maps LVGL key events (arrow keys via a keypad
  input device) onto panel navigation/editing.
- `top_frame.cpp/h` - wires a screen + panel + input handler together.
- `main_app.cpp` - entry point. On Windows this drives LVGL's built-in GDI
  window/keyboard driver so the UI can be built and exercised without any
  meter hardware attached.

## Menus

- **S1** - main screen: set ISO and exposure compensation (Cmp), and choose
  aperture-priority, shutter-priority or **PROG** by pressing Enter on `f/`
  or `Spd` - either cell cycles through all three (f/-locked -> Spd-locked
  -> PROG -> ...), shown as yellow (locked, edit it with Up/Down) or green
  (PROG - neither locked, the meter picks both: anchors near a safe 1/60s
  handheld shutter speed and derives aperture from it, adapting gracefully
  once that runs past the lens's range in extreme light). PROG is folded
  into the existing `f/`/`Spd` toggle rather than a third button since
  S1's 2x2 grid has no free cell for one. ISO has its own, independent
  Enter-toggled **Auto-ISO** (green "A") - same as a real camera, it's
  separate from the P/A/S choice above, not implied by it: prefers ISO
  100 and only raises it as far as needed to reach a sensible f/8 @
  1/60s combo at the metered light level. `f/` and `Spd` are only
  Up/Down-editable while they're the *locked* (yellow) field - in
  shutter-priority or PROG, `f/` is computed, not set, so Up/Down
  correctly does nothing there; likewise Up/Down does nothing on ISO
  while Auto-ISO is on. S1 also shows the same exposure-error arrow the
  shooting screens do - its two rows are 24px (not 32px) to leave the
  matching 16px bottom strip for it, since the computed field quantizes
  to the nearest table entry here too.
- **S2** - colorimeter read-out: a color swatch, compact L\*u\*v\*/RGB
  numbers, and a warm<->cool color-temperature gradient strip with a
  marker, all hand-drawn by `disp_panel_draw_colorimeter()`. `Col.Temp.`
  is the only field you take a reading on; the swatch, L\*u\*v\* and RGB
  are derived from it via real colorimetry (`lm_cct_to_rgb()`,
  `lm_cct_to_uv()` in `light_meter.h`), not stored independently.
- **C1** - single spot reading (`EV` field, or `disp_panel_set_ev_val()`).
- **A1** - averages two spot readings, Low/High (`L`/`H` fields, or
  `..._ev_val1/2()`), and shows the delta between them.
- **Z1** - Zone-system placement: exposes for the shadow reading (`1EV`,
  same underlying value as A1's `L`) placed two stops down at Zone III, so
  shadow detail survives; the highlight reading (`2EV`/`H`) is shown for
  reference only. `1EV`/`2EV` and A1's `L`/`H` are the same two stored
  readings viewed from two menus - take one on either screen and both
  update.
- **F1**/**F2** - two pages of the *same* single-flash reading (not two
  separate flashes - multi-pop "open flash" metering is a real but niche
  studio technique, not something a general handheld meter should model
  as its own mode). Both compute exposure from `meterEv100` (F1's `EV`
  field, shared with S1 - one sensor) and F1's `R` (the flash:ambient
  ratio's numerator, e.g. "4" for 4:1) - `R` is Up/Down-editable on F1
  (doubles/halves per press: 1, 2, 4, 8, ...), converted from that ratio
  to stops via `log2()`. F2 additionally shows duration readouts for
  that same pop (`t.1`/`t.5` fields, or `..._f1t/f2t()`) and their delta -
  informational only, since flash meters integrate total light output
  regardless of duration. `t.1` (time above 10% of peak intensity) is
  always >= `t.5` (time above 50% of peak), so the delta (`t.5` - `t.1`)
  is shown signed and never positive.

In C1/A1/Z1/F1/F2, `P` toggles between aperture- and shutter-priority
read-out for that menu, shown in yellow like S1's locked field - it's the
one thing you explicitly picked on that screen, even though (unlike S1)
neither `f/` nor `Spd` is itself directly editable there. The other
selectable fields (`EV`, `L`/`H`, `1EV`/`2EV`, `1t`/`2t`) are the raw
sensor readings themselves - Enter on one "takes a reading" (a bounded
random walk from its current value, standing in for a real
photodiode/timing sensor) and recomputes exposure; wire up real hardware
by calling the matching `disp_panel_set_*()` from an ADC/I2C callback
instead, same as before. All five shooting screens also show a tiny
artificial-horizon roll indicator in the empty gap between their left and
right columns - Up/Down nudges it for desktop testing (except on F1 while
`R` is selected, where Up/Down edits the ratio instead), or drive it from
a real accelerometer via `disp_panel_set_roll_deg()`. Past ±45° it
auto-detects a portrait/vertical grip (like a phone auto-rotating) and
reorients the gauge accordingly.

The blinking arrow (and OVR/UDR overflow indicators) show how far the
current f/ + Spd combination is from the metered target, in stops - it's
derived automatically, not user-driven.

## Wiring real hardware

`disp_panel_set_meter_ev100()` and the other `disp_panel_set_*` setters are
the integration points for real sensors (light meter photodiode, color
sensor, flash timing) - call them from your ADC/I2C read callback and the
panel will recompute the suggested exposure and redraw. The S2 setters
(`disp_panel_set_ls_val()`/`_us_val()`/`_vs_val()`/`_r_val()`/`_g_val()`/
`_b_val()`/`_ct_val()`) are independent - a real color sensor measures
RGB/XYZ directly and your firmware derives CT/L\*u\*v\* from that (the
`lm_cct_to_rgb()`/`lm_cct_to_uv()` helpers in `light_meter.h` are there to
reuse either direction); the desktop build has no such sensor, so it goes
the other way and derives all of them from one simulated CT for internal
consistency (see `disp_panel_take_color_reading()`).

For a real board, replace the Windows display/input driver in
`main_app.cpp` with your panel and button drivers, matching the pattern
already used there (`lv_indev_create()` + `LV_INDEV_TYPE_KEYPAD`).

## Building

```sh
cmake --preset x64-debug
cmake --build out/build/x64-debug
```

(Or open the folder in Visual Studio, which picks up `CMakePresets.json`
automatically.) The desktop build opens a small 128x64 window (no zoom -
LVGL's Windows driver in application mode, so the window is pixel-for-pixel
what the real 128x64 panel would show); arrow keys navigate/edit, Enter
activates/toggles.
