#include "top_frame.h"
#include <stdlib.h>

top_frame_t* top_frame_create(const char* title)
{
    (void)title; /* see header comment - no direct LVGL equivalent of a window title */

    top_frame_t* frame = (top_frame_t*)lv_malloc(sizeof(top_frame_t));
    LV_ASSERT_MALLOC(frame);

    /* SetClientSize(128, 64) */
    frame->screen = lv_obj_create(NULL);
    lv_obj_set_size(frame->screen, 128, 64);
    lv_obj_set_style_pad_all(frame->screen, 0, 0);
    lv_obj_set_style_border_width(frame->screen, 0, 0);
    lv_obj_set_style_bg_color(frame->screen, lv_color_black(), 0);

    /* auto* panel = new dispPanel(this); panel->SetSize(GetClientRect()); */
    frame->panel = disp_panel_create(frame->screen);
    lv_obj_set_pos(disp_panel_get_obj(frame->panel), 0, 0);
    lv_obj_set_size(disp_panel_get_obj(frame->panel), 128, 64);

    /* new inputHandler(panel); */
    frame->input = input_handler_create(frame->panel, NULL);

    lv_screen_load(frame->screen);

    return frame;
}

void top_frame_destroy(top_frame_t* frame)
{
    if (!frame) return;
    input_handler_destroy(frame->input);
    disp_panel_destroy(frame->panel);
    if (frame->screen) lv_obj_delete(frame->screen);
    lv_free(frame);
}
