#include "sim_sensor.h"

#include <math.h>
#include <stdlib.h>

/* Minimum gap between the simulated t.1 and t.5 - matches F2's "%.1f"
 * display precision so their delta never rounds to "0.0". */
#define FT_GAP_MIN 0.1f

/* A real sensor re-reads whatever it's still pointed at, so back-to-back
 * presses land near the last value rather than jumping anywhere in range -
 * a bounded random walk instead of a fresh uniform draw. */
static float jitter_reading(float base, float spread, float lo, float hi)
{
    float r = ((float)(rand() % 2001) - 1000.0f) / 1000.0f; /* -1..1 */
    float v = base + r * spread;
    if (v < lo) v = lo;
    if (v > hi) v = hi;
    return v;
}

static bool sim_read(void* ctx, lm_reading_t what, float* value)
{
    sim_sensor_t* sim = (sim_sensor_t*)ctx;
    if (what < 0 || what >= LM_READ_COUNT) return false;

    float* v = &sim->value[what];
    if (sim->taken[what]) /* the first reading is the starting value */
    {
        switch (what)
        {
        case LM_READ_COLOR:
            *v = jitter_reading(*v, 800.0f, 2000.0f, 10000.0f);
            break;
        /* t.1/t.5 are decay times for the same pop: a real flash's output
         * decays smoothly, so t.1 is always strictly longer than t.5. */
        case LM_READ_FLASH_T1:
            *v = fmaxf(jitter_reading(*v, 0.4f, 0.1f, 5.0f), sim->value[LM_READ_FLASH_T5] + FT_GAP_MIN);
            break;
        case LM_READ_FLASH_T5:
            *v = fmaxf(fminf(jitter_reading(*v, 0.4f, 0.1f, 5.0f), sim->value[LM_READ_FLASH_T1] - FT_GAP_MIN), 0.1f);
            break;
        default:
            *v = jitter_reading(*v, 1.5f, -2.0f, 18.0f);
            break;
        }
    }
    sim->taken[what] = true;
    *value = *v;
    return true;
}

lm_sensor_t sim_sensor_init(sim_sensor_t* sim)
{
    *sim = sim_sensor_t();
    sim->value[LM_READ_SPOT]           = 12.0f; /* ~overcast daylight */
    sim->value[LM_READ_SPOT_SHADOW]    = 11.0f;
    sim->value[LM_READ_SPOT_HIGHLIGHT] = 13.0f;
    sim->value[LM_READ_FLASH]          = 12.0f;
    sim->value[LM_READ_FLASH_T1]       = 1.2f;
    sim->value[LM_READ_FLASH_T5]       = 1.1f;
    sim->value[LM_READ_COLOR]          = 5500.0f; /* ~daylight */

    lm_sensor_t sensor = { sim_read, sim, true };
    return sensor;
}
