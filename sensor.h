#pragma once

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Where readings come from. The panel never makes up a value: it asks the
 * sensor attached with disp_panel_set_sensor(), and shows "--" for whatever
 * has not been read. A hardware target implements read() on top of its own
 * driver; sim_sensor.h is the desktop simulator's stand-in.
 */
typedef enum
{
    LM_READ_SPOT,           /* C1's spot, EV at ISO 100 */
    LM_READ_SPOT_SHADOW,    /* A1/Z1's first spot, EV at ISO 100 */
    LM_READ_SPOT_HIGHLIGHT, /* A1/Z1's second spot, EV at ISO 100 */
    LM_READ_FLASH,          /* F1/F2's flash, EV at ISO 100 */
    LM_READ_FLASH_T1,       /* time the flash is above 10% of its peak (t.1), in the unit F2 shows */
    LM_READ_FLASH_T5,       /* time the flash is above 50% of its peak (t.5), in the unit F2 shows */
    LM_READ_COLOR,          /* correlated color temperature, in kelvin */
    LM_READ_COUNT
} lm_reading_t;

typedef struct
{
    /* Takes one reading. Returns false if it could not (no light, no flash,
     * a driver error, a channel the hardware lacks); the field then shows
     * "--" instead of the previous value. */
    bool (*read)(void* ctx, lm_reading_t what, float* value);
    void* ctx;
    /* True if the values are not measurements. The panel then shows "SIM"
     * on every screen. */
    bool  simulated;
} lm_sensor_t;

#ifdef __cplusplus
}
#endif
