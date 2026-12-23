#include "disp_panel.h"
#include "gfx_fb.h"
#include "input_handler.h"
#include "light_meter.h"
#include "reciprocity.h"
#include "sim_sensor.h"
#include "top_frame.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>

namespace
{
    int g_failures = 0;

    void check(bool cond, const char* expr, int line)
    {
        if (!cond)
        {
            std::fprintf(stderr, "FAIL line %d: %s\n", line, expr);
            g_failures++;
        }
    }

    #define CHECK(expr) check((expr), #expr, __LINE__)

    bool approx(float a, float b, float eps = 1e-3f)
    {
        return std::isfinite(a) && std::isfinite(b) && std::fabs(a - b) <= eps;
    }

    int count_nonzero_pixels(const uint16_t* px, int n)
    {
        int c = 0;
        for (int i = 0; i < n; i++)
        {
            if (px[i] != 0) c++;
        }
        return c;
    }

    void test_light_meter_math_and_tokens()
    {
        CHECK(approx(lm_ev100_from_lux(2.5f), 0.0f));
        CHECK(approx(lm_ev100_from_lux(500.0f), std::log2(200.0f)));
        CHECK(approx(lm_ev100_from_lux(0.0f), -100.0f));
        CHECK(approx(lm_ev100_from_lux(-5.0f), -100.0f));
        CHECK(approx(lm_ev100_from_lux(std::numeric_limits<float>::quiet_NaN()), -100.0f));

        CHECK(approx(lm_ev_at_iso(12.0f, 400.0f), 14.0f));
        CHECK(approx(lm_ev_at_iso(12.0f, 0.0f), 12.0f));
        CHECK(approx(lm_ev_at_iso(12.0f, std::numeric_limits<float>::quiet_NaN()), 12.0f));

        CHECK(approx(lm_ev_from_aperture_shutter(8.0f, 1.0f / 64.0f), 12.0f));
        CHECK(approx(lm_shutter_from_ev_aperture(12.0f, 8.0f), 1.0f / 64.0f));
        CHECK(approx(lm_aperture_from_ev_shutter(12.0f, 1.0f / 64.0f), 8.0f));
        CHECK(approx(lm_aperture_from_ev_shutter(std::numeric_limits<float>::quiet_NaN(), 1.0f), 0.0f));

        /* Valid option tokens */
        CHECK(approx(lm_parse_stop_token("5.6"), 5.6f));
        CHECK(approx(lm_parse_stop_token("1k"), 1000.0f));
        CHECK(approx(lm_parse_stop_token("-1 2/3"), -1.0f - 2.0f / 3.0f));
        CHECK(approx(lm_parse_stop_token("+1/3"), 1.0f / 3.0f));
        CHECK(approx(lm_parse_stop_token("1/125s"), 1.0f / 125.0f));
        CHECK(approx(lm_parse_stop_token("45m"), 2700.0f));
        CHECK(approx(lm_parse_stop_token("1h"), 3600.0f));

        /* Malformed tokens must reject cleanly */
        CHECK(approx(lm_parse_stop_token("12foo"), 0.0f));
        CHECK(approx(lm_parse_stop_token("1/2abc"), 0.0f));
        CHECK(approx(lm_parse_stop_token("1 2/3x"), 0.0f));
        CHECK(approx(lm_parse_stop_token("1/0s"), 0.0f));
        CHECK(approx(lm_parse_stop_token("/2"), 0.0f));
        CHECK(approx(lm_parse_stop_token("nan"), 0.0f));
        CHECK(approx(lm_parse_stop_token("inf"), 0.0f));
        CHECK(approx(lm_parse_stop_token(nullptr), 0.0f));

        const char* opts[] = { "100", "200", "400" };
        CHECK(lm_nearest_option(opts, 3, 210.0f, 1) == 1);
        CHECK(lm_nearest_option(opts, 3, std::numeric_limits<float>::quiet_NaN(), 1) == 0);
        CHECK(lm_nearest_option(nullptr, 0, 100.0f, 1) == 0);

        float u = 0.0f, v = 0.0f;
        lm_cct_to_uv(std::numeric_limits<float>::infinity(), &u, &v);
        CHECK(std::isfinite(u) && std::isfinite(v));
        lm_cct_to_uv(std::numeric_limits<float>::quiet_NaN(), &u, &v);
        CHECK(std::isfinite(u) && std::isfinite(v));

        int r = -1, g = -1, b = -1;
        lm_cct_to_rgb(std::numeric_limits<float>::quiet_NaN(), &r, &g, &b);
        CHECK(r >= 0 && r <= 255 && g >= 0 && g <= 255 && b >= 0 && b <= 255);
    }

    void test_reciprocity()
    {
        const float nan = std::numeric_limits<float>::quiet_NaN();
        auto corrected = [](const char* id, float t) { return lm_film_corrected_time(lm_find_film(id), t); };

        /* No film, no correction. */
        CHECK(lm_find_film("nope") == nullptr && lm_find_film(nullptr) == nullptr);
        CHECK(lm_film_corrected_time(nullptr, 500.0f) == 500.0f);

        /* Ilford's own example: HP5 Plus, 10 s metered, 20.4 s. */
        CHECK(approx(corrected("hp5", 10.0f), 20.417f, 0.01f));
        CHECK(corrected("hp5", 1.0f) == 1.0f && corrected("hp5", 0.5f) == 0.5f);

        /* The rows of the Kodak and Fujifilm tables. */
        CHECK(corrected("trix", 0.05f) == 0.05f && approx(corrected("trix", 0.1f), 0.1f));
        CHECK(approx(corrected("trix", 1.0f), 2.0f) && approx(corrected("trix", 10.0f), 50.0f, 0.01f));
        CHECK(approx(corrected("trix", 100.0f), 1200.0f));
        CHECK(approx(corrected("tmax100", 10.0f), 15.0f) && approx(corrected("tmax100", 100.0f), 200.0f));
        CHECK(corrected("tmax400", 0.9f) == 0.9f && approx(corrected("tmax400", 100.0f), 300.0f));
        CHECK(corrected("acros2", 119.0f) == 119.0f);
        CHECK(approx(corrected("acros2", 400.0f), 400.0f * std::sqrt(2.0f), 0.1f));

        /* Nothing is made up past the end of a table. */
        CHECK(corrected("trix", 101.0f) == 0.0f && corrected("acros2", 1001.0f) == 0.0f);

        /* Every film: never shorter than metered, never decreasing, unchanged below its threshold. */
        int count = 0;
        const lm_film_t* films = lm_films(&count);
        CHECK(count > 0);
        for (int i = 0; i < count; i++)
        {
            CHECK(lm_find_film(films[i].id) == &films[i]);
            CHECK(films[i].source && films[i].source[0]);
            const float below = films[i].threshold_s * 0.99f;
            CHECK(lm_film_corrected_time(&films[i], below) == below);
            float prev = 0.0f;
            for (float t = 0.01f; t < 1000.0f; t *= 1.07f)
            {
                const float c = lm_film_corrected_time(&films[i], t);
                if (c == 0.0f)
                {
                    CHECK(films[i].point_count > 0 && t > films[i].points[films[i].point_count - 1].metered_s);
                    break;
                }
                CHECK(c >= t * 0.9999f && c > prev);
                prev = c;
            }
        }

        CHECK(approx(lm_reciprocity_from_exponent(16.0f, 1.5f), 64.0f, 0.01f));
        CHECK(lm_reciprocity_from_exponent(0.25f, 1.5f) == 0.25f);
        CHECK(lm_reciprocity_from_exponent(16.0f, 0.9f) == 0.0f);
        CHECK(lm_reciprocity_from_exponent(16.0f, nan) == 0.0f && lm_reciprocity_from_exponent(nan, 1.3f) == 0.0f);
        CHECK(lm_reciprocity_from_exponent(1e30f, 3.0f) == 0.0f);
        CHECK(corrected("hp5", 0.0f) == 0.0f && corrected("trix", nan) == 0.0f);
    }

    void test_framebuffer_and_font()
    {
        fb_t fb;
        fb_clear(&fb, FB_COLOR_BLACK);
        CHECK(count_nonzero_pixels(fb.pixels, FB_WIDTH * FB_HEIGHT) == 0);

        /* Out-of-bounds pixels must be ignored safely */
        fb_pixel(&fb, -1, 0, FB_COLOR_WHITE);
        fb_pixel(&fb, FB_WIDTH, 0, FB_COLOR_WHITE);
        fb_pixel(&fb, 0, -1, FB_COLOR_WHITE);
        fb_pixel(&fb, 0, FB_HEIGHT, FB_COLOR_WHITE);
        CHECK(count_nonzero_pixels(fb.pixels, FB_WIDTH * FB_HEIGHT) == 0);

        /* Rect fill & border */
        fb_fill_rect(&fb, fb_area_t{ 2, 2, 5, 5 }, FB_COLOR_CYAN);
        CHECK(fb.pixels[2 * FB_WIDTH + 2] == FB_COLOR_CYAN);
        CHECK(fb.pixels[5 * FB_WIDTH + 5] == FB_COLOR_CYAN);
        CHECK(fb.pixels[6 * FB_WIDTH + 6] == FB_COLOR_BLACK);

        fb_clear(&fb, FB_COLOR_BLACK);
        fb_draw_triangle(&fb, fb_point_t{ 10, 10 }, fb_point_t{ 20, 10 }, fb_point_t{ 15, 18 }, FB_COLOR_WHITE);
        CHECK(fb.pixels[12 * FB_WIDTH + 15] == FB_COLOR_WHITE);

        /* Opposite winding order must also fill */
        fb_clear(&fb, FB_COLOR_BLACK);
        fb_draw_triangle(&fb, fb_point_t{ 20, 10 }, fb_point_t{ 10, 10 }, fb_point_t{ 15, 18 }, FB_COLOR_YELLOW);
        CHECK(fb.pixels[12 * FB_WIDTH + 15] == FB_COLOR_YELLOW);

        /* Font width and glyph rendering */
        CHECK(fb_text_width(nullptr) == 0);
        CHECK(fb_text_width("ISO") == 24);

        fb_clear(&fb, FB_COLOR_BLACK);
        fb_draw_text(&fb, 0, 0, FB_COLOR_WHITE, " ");
        CHECK(count_nonzero_pixels(fb.pixels, FB_WIDTH * FB_HEIGHT) == 0);

        fb_draw_text(&fb, 0, 0, FB_COLOR_WHITE, "0Af/-+*:>");
        CHECK(count_nonzero_pixels(fb.pixels, FB_WIDTH * FB_HEIGHT) > 20);
    }

    void test_panel_navigation_and_edge_cases()
    {
        top_frame_t* frame = top_frame_create("test");
        CHECK(frame != nullptr);
        CHECK(frame->panel != nullptr);
        CHECK(frame->input != nullptr);
        if (!frame || !frame->panel || !frame->input) return;

        disp_panel_t* p = frame->panel;
        const uint16_t* px = disp_panel_framebuffer(p);
        CHECK(px != nullptr);
        CHECK(disp_panel_is_dirty(p));
        CHECK(count_nonzero_pixels(px, FB_WIDTH * FB_HEIGHT) > 100);

        disp_panel_clear_dirty(p);
        CHECK(!disp_panel_is_dirty(p));

        /* Navigate across all 6 screens (S2 -> C1 -> A1 -> Z1 -> F1 -> F2) and back */
        input_handler_handle_key(frame->input, LM_KEY_RIGHT); /* -> C1 */
        CHECK(disp_panel_is_dirty(p));

        for (int i = 0; i < 40; i++)
            input_handler_handle_key(frame->input, LM_KEY_RIGHT);
        for (int i = 0; i < 40; i++)
            input_handler_handle_key(frame->input, LM_KEY_LEFT);

        /* Force extreme EV overflow and verify blink tick toggles framebuffer */
        disp_panel_set_menu(p, 1); /* C1 */
        disp_panel_set_ev_val(p, 30.0f);
        uint16_t snap1[FB_WIDTH * FB_HEIGHT];
        std::memcpy(snap1, px, sizeof(snap1));

        disp_panel_blink_tick(p);
        CHECK(std::memcmp(snap1, px, sizeof(snap1)) != 0);

        /* Non-finite and out-of-range setters must not corrupt state or crash */
        disp_panel_set_ev_val(p, std::numeric_limits<float>::quiet_NaN());
        disp_panel_set_roll_deg(p, std::numeric_limits<float>::infinity());
        disp_panel_set_ct_val(p, std::numeric_limits<float>::quiet_NaN());
        disp_panel_set_r_val(p, 0);
        disp_panel_set_menu(p, 4); /* F1 */
        disp_panel_select_cell(p, 1); /* R */
        input_handler_handle_key(frame->input, LM_KEY_UP);
        CHECK(count_nonzero_pixels(px, FB_WIDTH * FB_HEIGHT) > 100);

        /* Out-of-range RGB values on S2 must clamp cleanly */
        disp_panel_set_menu(p, 0); /* S2 */
        disp_panel_set_g_val(p, 999);
        disp_panel_set_b_val(p, -50);

        top_frame_destroy(frame);
    }

    /* Menu and field indices, as in disp_panel.cpp's tables. */
    enum { C1 = 1, A1 = 2, Z1 = 3, F1 = 4 };
    enum { C1_ISO = 3, C1_FSTOP = 4, C1_SPD = 5, C1_CMP = 6 };

    /* A panel with the simulator's starting readings: EV 12, spots at 11 and 13, flash at 12. */
    disp_panel_t* create_simulated_panel()
    {
        static sim_sensor_t sim;
        const lm_sensor_t sensor = sim_sensor_init(&sim);
        disp_panel_t* p = disp_panel_create();
        disp_panel_set_sensor(p, &sensor);
        disp_panel_read_all(p);
        return p;
    }

    void test_power_on_defaults()
    {
        disp_panel_t* p = create_simulated_panel();
        CHECK(p != nullptr);
        if (!p) return;
        disp_panel_set_menu(p, C1);

        /* EV 12 at ISO 100, f/8, no compensation: 1/64 s, shown as 1/60 s. */
        CHECK(approx(disp_panel_get_iso(p), 100.0f));
        CHECK(approx(disp_panel_get_aperture(p), 8.0f));
        CHECK(approx(disp_panel_get_shutter_s(p), 1.0f / 60.0f, 1e-5f));
        CHECK(approx(disp_panel_get_exposure_error(p), std::log2(64.0f / 60.0f)));
        disp_panel_destroy(p);
    }

    void test_solved_exposures()
    {
        disp_panel_t* p = create_simulated_panel();
        CHECK(p != nullptr);
        if (!p) return;

        /* Aperture priority: two stops more light, two stops less time. */
        disp_panel_set_menu(p, C1);
        disp_panel_set_ev_val(p, 14.0f);
        CHECK(approx(disp_panel_get_shutter_s(p), 1.0f / 250.0f, 1e-5f));

        /* One stop more ISO (three thirds) needs half the time again. */
        disp_panel_select_cell(p, C1_ISO);
        for (int i = 0; i < 3; i++) disp_panel_adjust_selected(p, 1);
        CHECK(approx(disp_panel_get_iso(p), 200.0f));
        CHECK(approx(disp_panel_get_shutter_s(p), 1.0f / 500.0f, 1e-5f));

        /* Shutter priority: a slower shutter closes the aperture. */
        disp_panel_select_cell(p, C1_SPD);
        disp_panel_adjust_selected(p, -1);
        disp_panel_adjust_selected(p, -1);
        CHECK(approx(disp_panel_get_shutter_s(p), 1.0f / 250.0f, 1e-5f));
        CHECK(approx(disp_panel_get_aperture(p), 11.0f));

        /* Program: 1/60 s, with the aperture taking up the rest. */
        disp_panel_activate_selected(p);
        disp_panel_set_ev_val(p, 11.0f);
        CHECK(approx(disp_panel_get_shutter_s(p), 1.0f / 60.0f, 1e-5f));
        CHECK(approx(disp_panel_get_aperture(p), 8.0f));
        CHECK(std::fabs(disp_panel_get_exposure_error(p)) < 0.25f);
        disp_panel_destroy(p);

        p = create_simulated_panel();
        CHECK(p != nullptr);
        if (!p) return;
        /* Average of 11 and 13; shadow 11 placed two stops down. */
        disp_panel_set_menu(p, A1);
        CHECK(approx(disp_panel_get_shutter_s(p), 1.0f / 60.0f, 1e-5f));
        disp_panel_set_menu(p, Z1);
        CHECK(approx(disp_panel_get_shutter_s(p), 1.0f / 125.0f, 1e-5f));
        /* A 4:1 flash ratio on EV 12 is two stops brighter. */
        disp_panel_set_menu(p, F1);
        disp_panel_set_r_val(p, 4);
        CHECK(approx(disp_panel_get_shutter_s(p), 1.0f / 250.0f, 1e-5f));
        disp_panel_destroy(p);
    }

    void test_compensation_direction()
    {
        disp_panel_t* p = create_simulated_panel();
        CHECK(p != nullptr);
        if (!p) return;
        const uint16_t* px = disp_panel_framebuffer(p);
        disp_panel_set_menu(p, C1);
        disp_panel_select_cell(p, C1_CMP);
        CHECK(disp_panel_get_cmp_adds_light(p));

        /* Default: +1 from 1/60 s at f/8 is a stop more light, 1/30 s. */
        for (int i = 0; i < 3; i++) disp_panel_adjust_selected(p, 1);
        CHECK(approx(disp_panel_get_shutter_s(p), 1.0f / 30.0f, 1e-5f));
        CHECK(std::fabs(disp_panel_get_exposure_error(p)) < 0.25f);

        /* Enter flips it: the same +1 is now a stop less, and the marker changes. */
        uint16_t before[FB_WIDTH * FB_HEIGHT];
        std::memcpy(before, px, sizeof(before));
        disp_panel_activate_selected(p);
        CHECK(!disp_panel_get_cmp_adds_light(p));
        CHECK(approx(disp_panel_get_shutter_s(p), 1.0f / 125.0f, 1e-5f));
        CHECK(before[50 * FB_WIDTH + 117] == 0); /* pointing up */
        CHECK(px[50 * FB_WIDTH + 117] != 0);     /* pointing down */

        /* It holds on other screens, and for -1. */
        disp_panel_set_menu(p, A1);
        CHECK(approx(disp_panel_get_shutter_s(p), 1.0f / 125.0f, 1e-5f));
        disp_panel_set_menu(p, C1);
        disp_panel_select_cell(p, C1_CMP);
        for (int i = 0; i < 6; i++) disp_panel_adjust_selected(p, -1);
        CHECK(approx(disp_panel_get_shutter_s(p), 1.0f / 30.0f, 1e-5f));
        disp_panel_set_cmp_adds_light(p, true);
        CHECK(approx(disp_panel_get_shutter_s(p), 1.0f / 125.0f, 1e-5f));

        /* Auto-ISO: in dim light, more light needs a higher ISO. */
        disp_panel_set_ev_val(p, 9.0f);
        disp_panel_select_cell(p, C1_ISO);
        disp_panel_activate_selected(p);
        const float iso_less = disp_panel_get_iso(p);
        disp_panel_set_cmp_adds_light(p, false);
        CHECK(approx(disp_panel_get_iso(p), iso_less * 4.0f, iso_less * 0.1f));
        disp_panel_destroy(p);
    }

    void test_needle_direction()
    {
        disp_panel_t* p = disp_panel_create();
        CHECK(p != nullptr);
        if (!p) return;
        const uint16_t* px = disp_panel_framebuffer(p);
        auto lit = [px](int x, int y) { return px[y * FB_WIDTH + x] != 0; };
        disp_panel_set_menu(p, C1);

        /* f/8 in very bright light: even 1/8000 s lets in about a stop too
         * much, so the needle sits right of center (x = 64). */
        disp_panel_set_ev_val(p, 20.0f);
        CHECK(approx(disp_panel_get_exposure_error(p), std::log2(16384.0f / 8000.0f)));
        CHECK(lit(70, 56));
        CHECK(!lit(58, 56));

        /* In near darkness even one hour is too short: left of center. */
        disp_panel_set_ev_val(p, -7.0f);
        CHECK(approx(disp_panel_get_exposure_error(p), std::log2(3600.0f / 8192.0f)));
        CHECK(lit(57, 56));
        CHECK(!lit(71, 56));

        /* Off the scale, the marker moves to the OVR (right) or UDR (left) end. */
        disp_panel_set_ev_val(p, 30.0f);
        CHECK(lit(80, 55));
        CHECK(!lit(48, 55));
        disp_panel_set_ev_val(p, -20.0f);
        CHECK(lit(48, 55));
        CHECK(!lit(80, 55));

        /* Opening up at 1/8000 s-limited light moves further right. */
        disp_panel_set_ev_val(p, 20.0f);
        const float before = disp_panel_get_exposure_error(p);
        disp_panel_select_cell(p, C1_FSTOP);
        disp_panel_adjust_selected(p, -1);
        CHECK(disp_panel_get_aperture(p) < 8.0f);
        CHECK(disp_panel_get_exposure_error(p) > before);
        disp_panel_destroy(p);
    }

    struct FakeSensor
    {
        float value;
        bool  ok;
        int   calls;
    };

    bool fake_read(void* ctx, lm_reading_t what, float* value)
    {
        FakeSensor* fake = static_cast<FakeSensor*>(ctx);
        fake->calls++;
        *value = (what == LM_READ_COLOR) ? 4000.0f : fake->value;
        return fake->ok;
    }

    bool has_color(const disp_panel_t* p, uint16_t color, int x0, int y0, int x1, int y1)
    {
        const uint16_t* px = disp_panel_framebuffer(p);
        for (int y = y0; y <= y1; y++)
            for (int x = x0; x <= x1; x++)
                if (px[y * FB_WIDTH + x] == color) return true;
        return false;
    }
    /* Shooting screens put "SIM" in the empty cell at the left of the second row. */
    bool shows_sim(const disp_panel_t* p) { return has_color(p, FB_COLOR_YELLOW, 4, 18, 28, 30); }
    bool shows_needle(const disp_panel_t* p) { return has_color(p, FB_COLOR_WHITE, 46, 52, 82, 58); }

    void test_no_sensor_shows_no_values()
    {
        disp_panel_t* p = disp_panel_create();
        CHECK(p != nullptr);
        if (!p) return;
        const uint16_t* px = disp_panel_framebuffer(p);
        uint16_t before[FB_WIDTH * FB_HEIGHT];

        /* Enter on every screen's read-outs leaves the picture as it was. */
        for (int menu = 0; menu < 6; menu++)
        {
            disp_panel_set_menu(p, menu);
            for (int field = 0; field < 3; field++)
            {
                if (menu == F1 && field == 1) continue; /* R is a setting */
                if (menu == C1 && field > 0) continue;
                disp_panel_select_cell(p, field);
                std::memcpy(before, px, sizeof(before));
                disp_panel_activate_selected(p);
                CHECK(std::memcmp(before, px, sizeof(before)) == 0);
            }
            if (menu == 0) continue;
            CHECK(!shows_needle(p));
            CHECK(!shows_sim(p));
            CHECK(disp_panel_get_shutter_s(p) == 0.0f);
            CHECK(approx(disp_panel_get_aperture(p), 8.0f)); /* locked by the user, not metered */
        }

        /* Whatever the meter would pick is unknown; what the user locks is not. */
        disp_panel_set_menu(p, C1);
        disp_panel_select_cell(p, C1_ISO);
        disp_panel_activate_selected(p);
        CHECK(disp_panel_get_iso(p) == 0.0f);
        disp_panel_select_cell(p, C1_SPD);
        disp_panel_adjust_selected(p, -1);
        CHECK(approx(disp_panel_get_shutter_s(p), 1.0f / 45.0f, 1e-5f));
        CHECK(disp_panel_get_aperture(p) == 0.0f);

        /* The average needs both spots. */
        disp_panel_set_menu(p, A1);
        disp_panel_set_ev_val1(p, 11.0f);
        CHECK(!shows_needle(p));
        disp_panel_set_ev_val2(p, 13.0f);
        CHECK(shows_needle(p));
        CHECK(disp_panel_get_aperture(p) > 0.0f);
        disp_panel_set_menu(p, 0); /* S2 */
        CHECK(!has_color(p, FB_COLOR_WHITE, 60, 1, 81, 2));
        disp_panel_destroy(p);
    }

    void test_readings_come_from_the_sensor()
    {
        disp_panel_t* p = create_simulated_panel();
        CHECK(p != nullptr);
        if (!p) return;
        disp_panel_set_menu(p, C1);
        CHECK(shows_sim(p));
        CHECK(shows_needle(p));
        disp_panel_set_menu(p, 0); /* S2 */
        CHECK(has_color(p, FB_COLOR_YELLOW, 44, 34, 68, 46));
        CHECK(has_color(p, FB_COLOR_WHITE, 60, 1, 81, 2)); /* L* has digits, which are taller than "--" */
        disp_panel_set_menu(p, C1);

        /* Attaching a real sensor drops the simulated values with the marker. */
        FakeSensor fake = { 14.0f, true, 0 };
        const lm_sensor_t sensor = { fake_read, &fake, false };
        disp_panel_set_sensor(p, &sensor);
        CHECK(!shows_sim(p));
        CHECK(!shows_needle(p));
        CHECK(disp_panel_get_shutter_s(p) == 0.0f);
        CHECK(fake.calls == 0);

        disp_panel_select_cell(p, 0);
        disp_panel_activate_selected(p);
        CHECK(fake.calls == 1);
        CHECK(approx(disp_panel_get_shutter_s(p), 1.0f / 250.0f, 1e-5f));
        CHECK(!shows_sim(p));

        /* A failed or non-finite reading must not leave the old one on screen. */
        fake.ok = false;
        disp_panel_activate_selected(p);
        CHECK(disp_panel_get_shutter_s(p) == 0.0f);
        fake.ok = true;
        disp_panel_activate_selected(p);
        CHECK(disp_panel_get_shutter_s(p) > 0.0f);
        fake.value = std::numeric_limits<float>::quiet_NaN();
        disp_panel_activate_selected(p);
        CHECK(disp_panel_get_shutter_s(p) == 0.0f);

        /* The off-scale marker goes too, and must not keep blinking. */
        fake.value = 30.0f;
        disp_panel_activate_selected(p);
        fake.ok = false;
        disp_panel_activate_selected(p);
        disp_panel_clear_dirty(p);
        disp_panel_blink_tick(p);
        CHECK(!disp_panel_is_dirty(p));
        CHECK(!shows_needle(p));

        disp_panel_set_sensor(p, nullptr);
        disp_panel_activate_selected(p);
        CHECK(disp_panel_get_shutter_s(p) == 0.0f);
        disp_panel_destroy(p);
    }

    /* S2's L* takes its lightness from C1's spot reading, not from the flash. */
    void test_s2_lightness_follows_the_ambient_reading()
    {
        disp_panel_t* p = disp_panel_create();
        CHECK(p != nullptr);
        if (!p) return;
        FakeSensor fake = { 8.0f, true, 0 };
        const lm_sensor_t sensor = { fake_read, &fake, false };
        disp_panel_set_sensor(p, &sensor);
        const uint16_t* px = disp_panel_framebuffer(p);
        uint16_t dim[FB_WIDTH * FB_HEIGHT];
        auto has_luv = [p]() { return has_color(p, FB_COLOR_WHITE, 60, 1, 81, 2); };
        auto read_on = [p](int menu) {
            disp_panel_set_menu(p, menu);
            disp_panel_select_cell(p, 0);
            disp_panel_activate_selected(p);
            disp_panel_set_menu(p, 0);
        };

        read_on(0);
        CHECK(!has_luv());
        read_on(F1);
        CHECK(!has_luv());

        /* Later spot readings update it without another color reading. */
        read_on(C1);
        CHECK(has_luv());
        std::memcpy(dim, px, sizeof(dim));
        fake.value = 16.0f;
        read_on(F1);
        CHECK(std::memcmp(dim, px, sizeof(dim)) == 0);
        read_on(C1);
        CHECK(has_luv());
        CHECK(std::memcmp(dim, px, sizeof(dim)) != 0);
        disp_panel_set_ev_val(p, 8.0f);
        CHECK(std::memcmp(dim, px, sizeof(dim)) == 0);

        fake.ok = false;
        read_on(C1);
        CHECK(!has_luv());

        /* Values the host sets are left alone. */
        disp_panel_set_ls_val(p, 50);
        disp_panel_set_ev_val(p, 12.0f);
        CHECK(has_luv());
        disp_panel_destroy(p);
    }

    void test_simulated_readings_stay_plausible()
    {
        sim_sensor_t sim;
        const lm_sensor_t sensor = sim_sensor_init(&sim);
        CHECK(sensor.simulated);
        float t1 = 0.0f, t5 = 0.0f, ev = 0.0f, ct = 0.0f;
        CHECK(sensor.read(sensor.ctx, LM_READ_FLASH_T1, &t1) && approx(t1, 1.2f));
        CHECK(sensor.read(sensor.ctx, LM_READ_FLASH_T5, &t5) && approx(t5, 1.1f));
        for (int i = 0; i < 1000; i++)
        {
            sensor.read(sensor.ctx, (i % 3) ? LM_READ_FLASH_T1 : LM_READ_FLASH_T5, (i % 3) ? &t1 : &t5);
            CHECK(t1 >= t5 + 0.099f && t5 >= 0.099f);
            sensor.read(sensor.ctx, LM_READ_SPOT, &ev);
            CHECK(ev >= -2.0f && ev <= 18.0f);
            sensor.read(sensor.ctx, LM_READ_COLOR, &ct);
            CHECK(ct >= 2000.0f && ct <= 10000.0f);
        }
        CHECK(!sensor.read(sensor.ctx, LM_READ_COUNT, &ev));
    }
}

int main()
{
    test_light_meter_math_and_tokens();
    test_reciprocity();
    test_framebuffer_and_font();
    test_panel_navigation_and_edge_cases();
    test_power_on_defaults();
    test_solved_exposures();
    test_compensation_direction();
    test_needle_direction();
    test_no_sensor_shows_no_values();
    test_readings_come_from_the_sensor();
    test_s2_lightness_follows_the_ambient_reading();
    test_simulated_readings_stay_plausible();

    if (g_failures != 0)
    {
        std::fprintf(stderr, "%d test check(s) failed\n", g_failures);
        return 1;
    }
    std::printf("All LightmeterTests passed.\n");
    return 0;
}
