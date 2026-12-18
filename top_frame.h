#pragma once

#include "disp_panel.h"
#include "input_handler.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct
{
    disp_panel_t*    panel;
    input_handler_t* input;
} top_frame_t;

top_frame_t* top_frame_create(const char* title);
void         top_frame_destroy(top_frame_t* frame);

#ifdef __cplusplus
}
#endif
