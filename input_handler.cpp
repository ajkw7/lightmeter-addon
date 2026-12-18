#include "input_handler.h"
#include <stdlib.h>

struct input_handler_s
{
    disp_panel_t* panel;
};

input_handler_t* input_handler_create(disp_panel_t* panel)
{
    if (!panel) return NULL;
    input_handler_t* handler = (input_handler_t*)calloc(1, sizeof(input_handler_t));
    if (!handler) return NULL;
    handler->panel = panel;
    return handler;
}

void input_handler_destroy(input_handler_t* handler)
{
    free(handler);
}

void input_handler_handle_key(input_handler_t* handler, lm_key_t key)
{
    if (!handler || !handler->panel) return;

    switch (key)
    {
    case LM_KEY_LEFT:
        disp_panel_move_selection(handler->panel, -1, 0);
        break;

    case LM_KEY_RIGHT:
        disp_panel_move_selection(handler->panel, 1, 0);
        break;

    case LM_KEY_UP:
        disp_panel_adjust_selected(handler->panel, 1);
        break;

    case LM_KEY_DOWN:
        disp_panel_adjust_selected(handler->panel, -1);
        break;

    case LM_KEY_ENTER:
        disp_panel_activate_selected(handler->panel);
        break;

    default:
        break;
    }
}
