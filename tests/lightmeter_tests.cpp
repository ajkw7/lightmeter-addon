#include "disp_panel.h"
#include "gfx_fb.h"
#include "input_handler.h"
#include "light_meter.h"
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
}

int main()
{
    test_light_meter_math_and_tokens();
    test_framebuffer_and_font();
    test_panel_navigation_and_edge_cases();

    if (g_failures != 0)
    {
        std::fprintf(stderr, "%d test check(s) failed\n", g_failures);
        return 1;
    }
    std::printf("All LightmeterTests passed.\n");
    return 0;
}
