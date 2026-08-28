#pragma once

/*
 * Exposure math for a handheld/on-camera light meter.
 *
 * These are plain functions with no dependency on disp_panel's UI state -
 * they take a metered EV (at ISO 100, i.e. what a photodiode + log-amp
 * front end produces) and the classic exposure equation
 * EV = log2(N^2 / t) and solve whichever side you need.
 *
 * lm_parse_stop_token() understands every cell format used by the
 * fstOptions / cmpOptions / isoOptions / spdOptions tables in
 * disp_panel.cpp ("5.6", "1k", "+1 1/3", "1/125s", "45m", "1h", ...) so
 * the same tables double as both the UI labels and the numeric domain
 * the math works in.
 */

#ifdef __cplusplus
extern "C" {
#endif

/* Incident-light EV at ISO 100 for a given illuminance in lux.
 * EV100 = log2(lux / 2.5), the constant used by most handheld meters. */
float lm_ev100_from_lux(float lux);

/* Shifts an ISO-100 EV reading to the EV value at the given ISO speed. */
float lm_ev_at_iso(float ev100, float iso);

/* EV = log2(N^2 / t) and its two inverses. */
float lm_ev_from_aperture_shutter(float aperture_n, float shutter_s);
float lm_shutter_from_ev_aperture(float ev, float aperture_n);
float lm_aperture_from_ev_shutter(float ev, float shutter_s);

/* Parses one option-table cell into a plain number: an f-number, a time
 * in seconds, an ISO speed, or an EV compensation in stops, depending on
 * which table it came from. Returns 0.0f for anything unparseable. */
float lm_parse_stop_token(const char* token);

/* Index into `options` whose parsed value is closest to `target`.
 * `log_scale` should be true for tables whose values are naturally
 * geometric (f-numbers, shutter speeds, ISO speeds) and false for
 * tables that are already a linear stop scale (exposure compensation). */
int lm_nearest_option(const char* const* options, int count, float target, int log_scale);

/* ------------------------------------------------------------------------
 * Colorimetry - for the S2 color-temperature read-out.
 * ------------------------------------------------------------------------ */

/* CIE 1976 (u', v') chromaticity of a Planckian (blackbody) radiator at
 * the given correlated color temperature, via Krystek's 1985 rational
 * approximation to the Planckian locus. Accurate for roughly 1000K-15000K,
 * which covers every light source a photographer meters against
 * (candlelight through open shade). */
void lm_cct_to_uv(float cct_k, float* u_prime, float* v_prime);

/* CIE 1976 L*u*v* chromaticity coordinates (u-star, v-star) from a
 * chromaticity and a lightness L* (0-100),
 * relative to a reference white point (u'n, v'n) - e.g. D65's
 * (0.1978, 0.4683) for "white" meaning daylight. */
void lm_luv_star(float u_prime, float v_prime, float u_prime_n, float v_prime_n,
                  float L_star, float* u_star, float* v_star);

/* Approximate perceptual RGB (0-255) for a blackbody radiator at the given
 * CCT (Tanner Helland's widely-used approximation) - what that color
 * temperature actually looks like, for the S2 swatch/RGB read-out. */
void lm_cct_to_rgb(float cct_k, int* r, int* g, int* b);

#ifdef __cplusplus
}
#endif
