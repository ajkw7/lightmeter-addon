/*
 * Equivalent of mainApp.cpp / mainApp.h (wxIMPLEMENT_APP + OnInit()).
 *
 * wxWidgets' wxIMPLEMENT_APP macro generates main() for you and calls
 * OnInit(). LVGL has no application object - you write main() (or your
 * RTOS task entry point) yourself, initialize LVGL, wire up a display
 * driver + input driver, and drive the timer handler in a loop.
 *
 * This desktop build uses LVGL's built-in Windows (GDI) driver so the UI
 * is runnable/testable without any real light-meter hardware attached;
 * arrow keys navigate/edit and Enter activates, matching input_handler.c.
 * Swap lv_windows_create_display()/lv_windows_acquire_keypad_indev() for
 * your real panel + button driver when targeting the actual board.
 */

#include "lvgl.h"
#include "include/lvgl/drivers/windows/lv_windows_display.h"
#include "include/lvgl/drivers/windows/lv_windows_input.h"
#include "top_frame.h"

int main(void)
{
    lv_init();

    lv_display_t* disp = lv_windows_create_display(
        L"Lightmeter Add-on",
        128, 64,
        /*zoom_level=*/100,
        /*allow_dpi_override=*/false,
        /*simulator_mode=*/false);
    if (!disp) return -1;

    /* The Windows driver creates/services its window on its own thread, so
     * anything that touches LVGL objects from here (the main thread) must
     * hold the LVGL lock - see docs/src/integration/pc/windows.mdx. */
    lv_lock();

    lv_indev_t* keypad = lv_windows_acquire_keypad_indev(disp);

    top_frame_t* frame = top_frame_create("");

    lv_group_t* group = lv_obj_get_group(disp_panel_get_obj(frame->panel));
    lv_indev_set_group(keypad, group);

    lv_unlock();

    while (1)
    {
        uint32_t time_till_next = lv_timer_handler();
        if (time_till_next == LV_NO_TIMER_READY) time_till_next = LV_DEF_REFR_PERIOD;
        lv_sleep_ms(time_till_next);
    }

    /* unreachable in this simple loop, but kept for completeness */
    top_frame_destroy(frame);
    return 0;
}
