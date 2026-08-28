#pragma once

#include "lvgl.h"
#include "disp_panel.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct input_handler_s input_handler_t;

/* Equivalent of inputHandler::inputHandler(dispPanel*).
 *
 * In the wx version the handler bound itself directly to raw OS key
 * events (wxEVT_CHAR_HOOK). LVGL routes keys through an input device
 * (LV_INDEV_TYPE_KEYPAD/ENCODER) and a focus group instead, so this
 * function:
 *   1. puts the panel's canvas object into `group` (creates one if NULL
 *      is passed) and focuses it,
 *   2. registers an LV_EVENT_KEY callback that reproduces the original
 *      switch/case behaviour (arrow keys move the selection / arrow
 *      indicator, Enter activates the selection).
 *
 * The actual hardware buttons still need a keypad input driver
 * (lv_indev_create with LV_INDEV_TYPE_KEYPAD) whose read callback
 * reports LV_KEY_LEFT / LV_KEY_RIGHT / LV_KEY_UP / LV_KEY_DOWN /
 * LV_KEY_ENTER - that belongs in your board support code, not here,
 * just like the wx version left OS key delivery to wxWidgets. */
input_handler_t* input_handler_create(disp_panel_t* panel, lv_group_t* group);

void input_handler_destroy(input_handler_t* handler);

#ifdef __cplusplus
}
#endif
