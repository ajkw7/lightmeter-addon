#include "light_meter.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

float lm_ev100_from_lux(float lux)
{
    if (lux <= 0.0f) return -100.0f; /* effectively "no light" */
    return log2f(lux / 2.5f);
}

float lm_ev_at_iso(float ev100, float iso)
{
    if (iso <= 0.0f) iso = 100.0f;
    return ev100 + log2f(iso / 100.0f);
}

float lm_ev_from_aperture_shutter(float aperture_n, float shutter_s)
{
    if (shutter_s <= 0.0f) shutter_s = 1e-6f;
    return log2f((aperture_n * aperture_n) / shutter_s);
}

float lm_shutter_from_ev_aperture(float ev, float aperture_n)
{
    return (aperture_n * aperture_n) * exp2f(-ev);
}

float lm_aperture_from_ev_shutter(float ev, float shutter_s)
{
    float n2 = exp2f(ev) * shutter_s;
    return (n2 > 0.0f) ? sqrtf(n2) : 0.0f;
}

/* Parses "3/4" or "1 2/3" (leading integer, optional space, then a/b) into a float. */
static float parse_fraction(const char* text)
{
    float whole = 0.0f;
    const char* frac_part = text;

    const char* space = strchr(text, ' ');
    if (space)
    {
        whole = (float)atof(text);
        frac_part = space + 1;
    }

    const char* slash = strchr(frac_part, '/');
    if (slash)
    {
        float num = (float)atof(frac_part);
        float den = (float)atof(slash + 1);
        return whole + ((den != 0.0f) ? (num / den) : 0.0f);
    }

    return whole + (float)atof(frac_part);
}

float lm_parse_stop_token(const char* token)
{
    if (!token || !*token) return 0.0f;

    char buf[32];
    size_t len = strlen(token);
    if (len >= sizeof(buf)) len = sizeof(buf) - 1;
    memcpy(buf, token, len);
    buf[len] = '\0';

    const char* p = buf;
    float sign = 1.0f;
    if (*p == '+') { p++; }
    else if (*p == '-') { sign = -1.0f; p++; }

    size_t plen = strlen(p);
    float unit_mult = 1.0f;
    if (plen > 0)
    {
        char last = p[plen - 1];
        char stripped[32];
        switch (last)
        {
        case 'h': unit_mult = 3600.0f; break; /* hours -> seconds */
        case 'm': unit_mult = 60.0f;   break; /* minutes -> seconds */
        case 's': unit_mult = 1.0f;    break; /* seconds, already the base unit */
        case 'k': unit_mult = 1000.0f; break; /* "1k" -> 1000 (f-number table) */
        default:  unit_mult = 0.0f;    break; /* no unit suffix present */
        }

        if (unit_mult != 0.0f)
        {
            memcpy(stripped, p, plen - 1);
            stripped[plen - 1] = '\0';
            return sign * parse_fraction(stripped) * unit_mult;
        }
    }

    return sign * parse_fraction(p);
}

int lm_nearest_option(const char* const* options, int count, float target, int log_scale)
{
    int best = 0;
    float best_dist = INFINITY;

    for (int i = 0; i < count; i++)
    {
        float value = lm_parse_stop_token(options[i]);
        float dist;

        if (log_scale && value > 0.0f && target > 0.0f)
            dist = fabsf(log2f(value) - log2f(target));
        else
            dist = fabsf(value - target);

        if (dist < best_dist)
        {
            best_dist = dist;
            best = i;
        }
    }

    return best;
}

/* ------------------------------------------------------------------------
 * Colorimetry
 * ------------------------------------------------------------------------ */

void lm_cct_to_uv(float cct_k, float* u_prime, float* v_prime)
{
    float t = cct_k;
    float t2 = t * t;

    float u = (0.860117757f + 1.54118254e-4f * t + 1.28641212e-7f * t2) /
              (1.0f + 8.42420235e-4f * t + 7.08145163e-7f * t2);
    float v = (0.317398726f + 4.22806245e-5f * t + 4.20481691e-8f * t2) /
              (1.0f - 2.89741816e-5f * t + 1.61456053e-7f * t2);

    *u_prime = u;
    *v_prime = 1.5f * v; /* CIE 1960 (u,v) -> CIE 1976 (u',v') */
}

void lm_luv_star(float u_prime, float v_prime, float u_prime_n, float v_prime_n,
                  float L_star, float* u_star, float* v_star)
{
    *u_star = 13.0f * L_star * (u_prime - u_prime_n);
    *v_star = 13.0f * L_star * (v_prime - v_prime_n);
}

static int clamp_u8(float v)
{
    if (v < 0.0f) return 0;
    if (v > 255.0f) return 255;
    return (int)lroundf(v);
}

void lm_cct_to_rgb(float cct_k, int* r, int* g, int* b)
{
    /* Tanner Helland's piecewise polynomial fit to the blackbody locus,
     * parameterized on CCT/100 - a standard, widely-reused approximation
     * for "what does this color temperature look like". */
    float t = cct_k / 100.0f;
    float red, green, blue;

    if (t <= 66.0f)
    {
        red = 255.0f;
    }
    else
    {
        red = 329.698727446f * powf(t - 60.0f, -0.1332047592f);
    }

    if (t <= 66.0f)
    {
        green = 99.4708025861f * logf(t) - 161.1195681661f;
    }
    else
    {
        green = 288.1221695283f * powf(t - 60.0f, -0.0755148492f);
    }

    if (t >= 66.0f)
    {
        blue = 255.0f;
    }
    else if (t <= 19.0f)
    {
        blue = 0.0f;
    }
    else
    {
        blue = 138.5177312231f * logf(t - 10.0f) - 305.0447927307f;
    }

    *r = clamp_u8(red);
    *g = clamp_u8(green);
    *b = clamp_u8(blue);
}
