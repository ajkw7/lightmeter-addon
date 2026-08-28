#pragma once

#include "lvgl.h"
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ------------------------------------------------------------------------
 * Data model  (equivalent of the wx TextAlign / Button / Menu structs)
 * ------------------------------------------------------------------------ */

typedef enum
{
    TEXT_ALIGN_LEFT,
    TEXT_ALIGN_CENTER,
    TEXT_ALIGN_RIGHT
} text_align_t;

typedef struct
{
    lv_area_t   rect;          /* x1,y1,x2,y2 - build with RECT_XYWH() below */
    const char* text;
    const char* value;
    text_align_t align;
    bool        selectable;
    bool        small_font;
} button_t;

typedef struct
{
    const button_t* buttons;
    int              button_count;
} menu_t;

/* Helper to build an lv_area_t the same way wxRect(x,y,w,h) was used */
#define RECT_XYWH(x, y, w, h) { (x), (y), (x) + (w) - 1, (y) + (h) - 1 }

/* ------------------------------------------------------------------------
 * disp_panel object
 * ------------------------------------------------------------------------ */

typedef struct disp_panel_s disp_panel_t;

/* Creates the panel (a canvas widget) as a child of `parent` and starts the
 * blinking-arrow timer. Mirrors dispPanel::dispPanel(wxWindow*). */
disp_panel_t* disp_panel_create(lv_obj_t* parent);

/* Destroys the panel, its canvas buffer and its timer. */
void disp_panel_destroy(disp_panel_t* panel);

/* The underlying LVGL widget (canvas). Use this to add it to a group,
 * position it, etc. */
lv_obj_t* disp_panel_get_obj(disp_panel_t* panel);

/* -------- navigation / activation (was public in dispPanel) ------------ */
void disp_panel_move_selection(disp_panel_t* panel, int dx, int dy);
void disp_panel_select_cell(disp_panel_t* panel, int index);
void disp_panel_activate_selected(disp_panel_t* panel);
int  disp_panel_get_selected(const disp_panel_t* panel);

/* Adjusts (cycles) the value/option index of the currently selected field,
 * e.g. Up/Down on the f/, Cmp, Spd or ISO cell (present on every shooting
 * screen - C1/A1/Z1/F1/F2). dir is +1 or -1. No-op on fields that are
 * read-outs rather than user-editable (e.g. f/ when shutter-priority is
 * active, or any of that screen's own metering fields). */
void disp_panel_adjust_selected(disp_panel_t* panel, int dir);

/* -------- value setters (was public in dispPanel) ----------------------- */

/* Primary meter reading (incident/reflective), in EV @ ISO 100, as
 * produced by the light sensor for the F1/F2 (flash) screens.
 * Recomputes the suggested f/ or Spd and the exposure-error indicator. */
void disp_panel_set_meter_ev100(disp_panel_t* panel, float ev100);

/* Roll angle for the LVL horizon indicator, in degrees (+ = clockwise
 * tilt). Feed this from an accelerometer/tilt sensor on real hardware. */
void disp_panel_set_roll_deg(disp_panel_t* panel, float degrees);

void disp_panel_set_ev_val(disp_panel_t* panel, float value);
void disp_panel_set_ev_val1(disp_panel_t* panel, float value);
void disp_panel_set_ev_val2(disp_panel_t* panel, float value);
void disp_panel_set_ev_val_delta(disp_panel_t* panel, float value);
void disp_panel_set_f1t(disp_panel_t* panel, float value);
void disp_panel_set_f2t(disp_panel_t* panel, float value);
void disp_panel_set_ft_delta(disp_panel_t* panel, float value);
void disp_panel_set_ls_val(disp_panel_t* panel, int value);
void disp_panel_set_us_val(disp_panel_t* panel, int value);
void disp_panel_set_vs_val(disp_panel_t* panel, int value);
void disp_panel_set_r_val(disp_panel_t* panel, int value);
void disp_panel_set_g_val(disp_panel_t* panel, int value);
void disp_panel_set_b_val(disp_panel_t* panel, int value);
void disp_panel_set_ct_val(disp_panel_t* panel, float value);

/* SetMenu() was `private` + `friend class inputHandler` in the wx version.
 * Exposed here for input_handler.c; treat as internal API. */
void disp_panel_set_menu(disp_panel_t* panel, int menu);

#ifdef __cplusplus
}
#endif
