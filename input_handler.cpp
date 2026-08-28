#include "input_handler.h"
#include <stdlib.h>

struct input_handler_s
{
    disp_panel_t* panel;
    lv_group_t*   group;
    bool          owns_group;
};

static void on_key(lv_event_t* e)
{
    input_handler_t* handler = (input_handler_t*)lv_event_get_user_data(e);
    uint32_t key = lv_event_get_key(e);

    switch (key)
    {
    case LV_KEY_LEFT:
        disp_panel_move_selection(handler->panel, -1, 0);
        break;

    case LV_KEY_RIGHT:
        disp_panel_move_selection(handler->panel, 1, 0);
        break;

    case LV_KEY_UP:
        disp_panel_adjust_selected(handler->panel, 1);
        break;

    case LV_KEY_DOWN:
        disp_panel_adjust_selected(handler->panel, -1);
        break;

    case LV_KEY_ENTER:
        disp_panel_activate_selected(handler->panel);
        break;

    default:
        /* not handled - equivalent of e.Skip() */
        break;
    }
}

input_handler_t* input_handler_create(disp_panel_t* panel, lv_group_t* group)
{
    input_handler_t* handler = (input_handler_t*)lv_malloc(sizeof(input_handler_t));
    LV_ASSERT_MALLOC(handler);

    handler->panel = panel;
    handler->owns_group = (group == NULL);
    handler->group = group ? group : lv_group_create();

    lv_obj_t* obj = disp_panel_get_obj(panel);

    /* make the canvas focusable/keyable, then focus it (was SetFocus()) */
    lv_obj_set_clickable(obj, true);
    lv_group_add_obj(handler->group, obj);
    lv_group_focus_obj(obj);

    lv_obj_add_event_cb(obj, on_key, LV_EVENT_KEY, handler);

    return handler;
}

void input_handler_destroy(input_handler_t* handler)
{
    if (!handler) return;
    if (handler->owns_group && handler->group) lv_group_delete(handler->group);
    lv_free(handler);
}
