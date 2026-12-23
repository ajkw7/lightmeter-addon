#pragma once

#include "sensor.h"

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Made-up readings for the desktop simulator. Not part of lightmeter_core,
 * so a hardware build does not contain it.
 */
typedef struct
{
    float value[LM_READ_COUNT];
    bool  taken[LM_READ_COUNT];
} sim_sensor_t;

/* Resets `sim` to its starting values and returns a sensor that reads from
 * it. `sim` must outlive the panel the sensor is attached to. */
lm_sensor_t sim_sensor_init(sim_sensor_t* sim);

#ifdef __cplusplus
}
#endif
