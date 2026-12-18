#pragma once

#include "disp_panel.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum
{
    LM_KEY_NONE = 0,
    LM_KEY_LEFT,
    LM_KEY_RIGHT,
    LM_KEY_UP,
    LM_KEY_DOWN,
    LM_KEY_ENTER
} lm_key_t;

typedef struct input_handler_s input_handler_t;

input_handler_t* input_handler_create(disp_panel_t* panel);
void             input_handler_destroy(input_handler_t* handler);
void             input_handler_handle_key(input_handler_t* handler, lm_key_t key);

#ifdef __cplusplus
}
#endif
