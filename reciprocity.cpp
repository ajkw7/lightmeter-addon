#include "reciprocity.h"

#include <math.h>
#include <string.h>

/* Ilford prints one exponent per film: Tc = Tm^P, and no correction for one second or less. */
#define ILFORD_SOURCE "Ilford, Film Reciprocity Failure Compensation (v2)"
/* https://www.ilfordphoto.com/wp/wp-content/uploads/2024/05/Reciprocity-Failure-Compensation-v2.pdf */
#define ILFORD_FILM(id, name, p) { id, name, ILFORD_SOURCE, 1.0f, p, NULL, 0 }

/* The first point of a Kodak table is the longest time it lists with no correction.
 * Where a sheet gives only a wider aperture ("change aperture"), the point is the
 * time that lets in as much light: metered * 2^stops. */

/* Kodak F-4017, October 2021: 1/10 s none, 1 s -> 2 s, 10 s -> 50 s, 100 s -> 1200 s.
 * The sheet pairs these with 10, 20 and 30 % less development.
 * https://kodakprofessional.com/sites/default/files/wysiwyg/film/f4017_trix_320400.pdf */
static const lm_recip_point_t trix_points[] =
{
    { 0.1f, 0.1f }, { 1.0f, 2.0f }, { 10.0f, 50.0f }, { 100.0f, 1200.0f },
};

/* Kodak F-4016, 2007: 1/10 s none, 1 s +1/3 stop (aperture only), 10 s -> 15 s, 100 s -> 200 s.
 * https://www.macodirect.de/media/pdf/56/88/e2/KTM104_Datenblatt_e.pdf */
static const lm_recip_point_t tmax100_points[] =
{
    { 0.1f, 0.1f }, { 1.0f, 1.259921f }, { 10.0f, 15.0f }, { 100.0f, 200.0f },
};

/* Kodak F-4043, 2016: 1 s none, 10 s +1/3 stop (aperture only), 100 s -> 300 s.
 * https://cdn.shopify.com/s/files/1/0339/5113/files/f4043_tmax_400.pdf */
static const lm_recip_point_t tmax400_points[] =
{
    { 1.0f, 1.0f }, { 10.0f, 12.59921f }, { 100.0f, 300.0f },
};

/* Fujifilm AF3-0258E: none below 120 s, +1/2 stop (aperture only) from 120 to 1000 s.
 * https://asset.fujifilm.com/www/ca/files/2020-07/fb477bd9803b3c27ab592edcf9f3567c/AF3-0258E_PIB-NEOPAN-100-ACROSII-135-3_data-sheet.pdf */
static const lm_recip_point_t acros2_points[] =
{
    { 120.0f, 169.7056f }, { 1000.0f, 1414.214f },
};

#define TABLE_FILM(id, name, source, points) \
    { id, name, source, points[0].metered_s, 0.0f, points, (int)(sizeof(points) / sizeof(points[0])) }

static const lm_film_t films[] =
{
    ILFORD_FILM("panf",     "Ilford Pan F Plus",       1.33f),
    ILFORD_FILM("fp4",      "Ilford FP4 Plus",         1.26f),
    ILFORD_FILM("hp5",      "Ilford HP5 Plus",         1.31f),
    ILFORD_FILM("delta100", "Ilford Delta 100",        1.26f),
    ILFORD_FILM("delta400", "Ilford Delta 400",        1.41f),
    ILFORD_FILM("delta3200","Ilford Delta 3200",       1.33f),
    ILFORD_FILM("xp2",      "Ilford XP2 Super",        1.31f),
    ILFORD_FILM("sfx",      "Ilford SFX 200",          1.43f),
    ILFORD_FILM("ortho",    "Ilford Ortho Plus",       1.25f),
    ILFORD_FILM("k100",     "Kentmere Pan 100",        1.26f),
    ILFORD_FILM("k400",     "Kentmere Pan 400",        1.30f),
    TABLE_FILM("trix",      "Kodak Tri-X 320/400",     "Kodak F-4017 (2021)", trix_points),
    TABLE_FILM("tmax100",   "Kodak T-Max 100",         "Kodak F-4016 (2007)", tmax100_points),
    TABLE_FILM("tmax400",   "Kodak T-Max 400",         "Kodak F-4043 (2016)", tmax400_points),
    TABLE_FILM("acros2",    "Fujifilm Neopan 100 Acros II", "Fujifilm AF3-0258E", acros2_points),
};

const lm_film_t* lm_films(int* count)
{
    if (count) *count = (int)(sizeof(films) / sizeof(films[0]));
    return films;
}

const lm_film_t* lm_find_film(const char* id)
{
    if (!id) return NULL;
    for (size_t i = 0; i < sizeof(films) / sizeof(films[0]); i++)
    {
        if (strcmp(films[i].id, id) == 0) return &films[i];
    }
    return NULL;
}

static bool valid_time(float t)
{
    return t > 0.0f && isfinite(t);
}

float lm_reciprocity_from_exponent(float metered_s, float exponent)
{
    if (!valid_time(metered_s) || !(exponent >= 1.0f) || !isfinite(exponent)) return 0.0f;
    if (metered_s <= 1.0f) return metered_s;
    float corrected = powf(metered_s, exponent);
    return isfinite(corrected) ? corrected : 0.0f;
}

float lm_film_corrected_time(const lm_film_t* film, float metered_s)
{
    if (!valid_time(metered_s)) return 0.0f;
    if (!film || metered_s < film->threshold_s) return metered_s;
    if (film->exponent > 0.0f) return lm_reciprocity_from_exponent(metered_s, film->exponent);

    const lm_recip_point_t* p = film->points;
    const int last = film->point_count - 1;
    /* A solved time can land a rounding error past the last point. */
    if (metered_s > p[last].metered_s * 1.0001f) return 0.0f;
    if (metered_s >= p[last].metered_s) return p[last].corrected_s;
    int i = 0;
    while (metered_s >= p[i + 1].metered_s) i++;
    float f = logf(metered_s / p[i].metered_s) / logf(p[i + 1].metered_s / p[i].metered_s);
    return p[i].corrected_s * powf(p[i + 1].corrected_s / p[i].corrected_s, f);
}
