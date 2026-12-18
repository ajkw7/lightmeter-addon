#include "top_frame.h"
#include <stdlib.h>

top_frame_t* top_frame_create(const char* title)
{
    (void)title;

    top_frame_t* frame = (top_frame_t*)calloc(1, sizeof(top_frame_t));
    if (!frame) return NULL;

    frame->panel = disp_panel_create();
    if (!frame->panel)
    {
        free(frame);
        return NULL;
    }

    frame->input = input_handler_create(frame->panel);
    if (!frame->input)
    {
        disp_panel_destroy(frame->panel);
        free(frame);
        return NULL;
    }

    return frame;
}

void top_frame_destroy(top_frame_t* frame)
{
    if (!frame) return;
    input_handler_destroy(frame->input);
    disp_panel_destroy(frame->panel);
    free(frame);
}
