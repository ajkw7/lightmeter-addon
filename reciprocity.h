#pragma once

/*
 * Reciprocity correction for long film exposures.
 *
 * Film loses sensitivity in long exposures, so the time a meter asks for is
 * too short. Each film here carries what its manufacturer publishes, either
 * an exponent (corrected = metered ^ exponent) or a table of times; see the
 * source of each in reciprocity.cpp. Digital sensors need none of this.
 */

#ifdef __cplusplus
extern "C" {
#endif

typedef struct
{
    float metered_s;
    float corrected_s;
} lm_recip_point_t;

typedef struct
{
    const char* id;     /* "hp5", as typed on a command line */
    const char* name;
    const char* source; /* the manufacturer's document */
    float threshold_s;  /* metered times below this need no correction */
    float exponent;     /* 0 when the film has a table instead */
    const lm_recip_point_t* points; /* ascending; the last ends the published data */
    int point_count;
} lm_film_t;

/* All known films; *count receives how many. */
const lm_film_t* lm_films(int* count);

/* The film with this id, or NULL. */
const lm_film_t* lm_find_film(const char* id);

/* metered_s ^ exponent above one second, metered_s unchanged up to there.
 * Returns 0.0f for a time that is not positive, an exponent below 1, or a
 * result that is not finite. */
float lm_reciprocity_from_exponent(float metered_s, float exponent);

/* The time to expose `film` for when the meter asks for metered_s. Between the
 * points of a table it interpolates on a log-log scale. No film (NULL) means no
 * correction. Returns 0.0f for an invalid time and for one past the end of the
 * manufacturer's table, where nothing is known. */
float lm_film_corrected_time(const lm_film_t* film, float metered_s);

#ifdef __cplusplus
}
#endif
