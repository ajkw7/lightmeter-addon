#pragma once

#include "lvgl.h"
#include "disp_panel.h"
#include "input_handler.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct
{
    lv_obj_t*         screen;
    disp_panel_t*     panel;
    input_handler_t*  input;
} top_frame_t;

/* Equivalent of topFrame::topFrame(const wxString& title).
 * Creates a 128x64 screen, a dispPanel filling it, and an inputHandler
 * bound to that panel, then loads the screen. `title` is accepted for
 * API parity but LVGL screens have no window title of their own; wire
 * it into a status bar/label of your own if you need one. */
top_frame_t* top_frame_create(const char* title);

void top_frame_destroy(top_frame_t* frame);

#ifdef __cplusplus
}
#endif
