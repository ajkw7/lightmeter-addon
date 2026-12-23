#pragma once

#include "gfx_fb.h"
#include "sensor.h"
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ------------------------------------------------------------------------
 * Data model
 * ------------------------------------------------------------------------ */

typedef enum
{
    TEXT_ALIGN_LEFT,
    TEXT_ALIGN_CENTER,
    TEXT_ALIGN_RIGHT
} text_align_t;

typedef struct
{
    fb_area_t    rect;          /* x1,y1,x2,y2 - build with RECT_XYWH() below */
    const char*  text;
    const char*  value;
    text_align_t align;
    bool         selectable;
    bool         small_font;
} button_t;

typedef struct
{
    const button_t* buttons;
    int             button_count;
} menu_t;

/* Helper to build an fb_area_t the same way wxRect(x,y,w,h) was used */
#define RECT_XYWH(x, y, w, h) { (x), (y), (x) + (w) - 1, (y) + (h) - 1 }

/* ------------------------------------------------------------------------
 * disp_panel object
 * ------------------------------------------------------------------------ */

typedef struct disp_panel_s disp_panel_t;

/* Creates the 128x64 RGB565 panel. It has no sensor and no readings yet, so
 * every measured or solved value shows "--". */
disp_panel_t* disp_panel_create(void);

/* Destroys the panel and frees its memory. */
void disp_panel_destroy(disp_panel_t* panel);

/* Returns the 128x64 RGB565 pixel buffer (FB_WIDTH * FB_HEIGHT uint16_t) for
 * DMA/SPI OLED transfer or desktop blitting, or NULL if panel is NULL. */
const uint16_t* disp_panel_framebuffer(const disp_panel_t* panel);

/* Dirty-tracking helpers so hardware/desktop drivers only flush on redraw. */
bool disp_panel_is_dirty(const disp_panel_t* panel);
void disp_panel_clear_dirty(disp_panel_t* panel);

/* Call every ~300 ms to blink the OVR/UDR exposure overflow indicator. */
void disp_panel_blink_tick(disp_panel_t* panel);

/* -------- navigation / activation ------------------------------------- */
void disp_panel_move_selection(disp_panel_t* panel, int dx, int dy);
void disp_panel_select_cell(disp_panel_t* panel, int index);
void disp_panel_activate_selected(disp_panel_t* panel);
int  disp_panel_get_selected(const disp_panel_t* panel);

/* Adjusts (cycles) the value/option index of the currently selected field. */
void disp_panel_adjust_selected(disp_panel_t* panel, int dir);

/* -------- readings ----------------------------------------------------- */
/* Attaches the sensor that Enter on a read-out field reads from (copied;
 * NULL detaches). Clears every value read or set so far. */
void disp_panel_set_sensor(disp_panel_t* panel, const lm_sensor_t* sensor);
/* Takes every kind of reading once, e.g. at power-on. */
void disp_panel_read_all(disp_panel_t* panel);

/* -------- solved exposure (read-only) --------------------------------- */
/* The settings shown on the shooting screens; solved on entering one.
 * 0 while the setting is the meter's to pick and the screen lacks a reading. */
float disp_panel_get_aperture(const disp_panel_t* panel);  /* f-number */
float disp_panel_get_shutter_s(const disp_panel_t* panel); /* seconds */
float disp_panel_get_iso(const disp_panel_t* panel);
/* What the needle shows, in stops: 0 is the balanced exposure, positive
 * (right, OVR) means the settings let in more light than that. */
float disp_panel_get_exposure_error(const disp_panel_t* panel);

/* -------- Cmp direction ------------------------------------------------ */
/* true (default): +1 gives one stop more light, as on a camera. false: +1
 * gives one stop less, as if the meter had read one EV higher. Enter on the
 * Cmp field switches it; the triangle beside "Cmp" points up or down. */
void disp_panel_set_cmp_adds_light(disp_panel_t* panel, bool adds_light);
bool disp_panel_get_cmp_adds_light(const disp_panel_t* panel);

/* -------- value setters ----------------------------------------------- */
/* For a host that pushes values itself. A value set here is shown as real. */
void disp_panel_set_meter_ev100(disp_panel_t* panel, float ev100);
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

void disp_panel_set_menu(disp_panel_t* panel, int menu);

#ifdef __cplusplus
}
#endif
