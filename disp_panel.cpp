#include "disp_panel.h"
#include "light_meter.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <math.h>
#include <time.h>

#define ARRAY_LEN(a) (int)(sizeof(a) / sizeof((a)[0]))
#define DEG2RAD(d) ((d) * 3.14159265f / 180.0f)

/* Minimum enforced gap between F2's t.1/t.5 readings, in seconds - matches
 * the "%.1f" display precision so their delta always rounds to a visibly
 * non-zero, negative number rather than "0.0". */
#define FT_GAP_MIN 0.1f

#define PANEL_W FB_WIDTH
#define PANEL_H FB_HEIGHT
/* Margin kept between text and a cell's own border. */
#define TEXT_PADDING 4

/* Exposure-error bar (bottom strip) - kept short and centered so ISO
 * (bottom-left) and Cmp (bottom-right, see SHOOTING_TAIL) have room in
 * the corners; OVR/UDR sit directly above the bar's own ends instead of
 * out in those corners. */
#define EXPOSURE_BAR_LEFT    44
#define EXPOSURE_BAR_RIGHT   84
#define EXPOSURE_BAR_Y       60
#define EXPOSURE_CLAMP_LEFT  46
#define EXPOSURE_CLAMP_RIGHT 82
#define EXPOSURE_CENTER      64
#define EXPOSURE_PX_PER_STOP 6.0f /* +-3 stops fills the clamp track */

/* ------------------------------------------------------------------------
 * Option tables (verbatim from dispPanel.cpp)
 * ------------------------------------------------------------------------ */

static const char* fstOptions[] =
{
    "0.7","0.8","0.9","1","1.1","1.2","1.4","1.6","1.8","2","2.2","2.5",
    "2.8","3.2","3.6","4","4.5","5.0","5.6","6.3","7.1","8","9","10","11",
    "13","14","16","18","20","22","25","29","32","36","40","45","51","57",
    "64","72","81","90","102","114","128","144","161","180","205","220",
    "256","290","313","360","410","444","512","581","627","720","813",
    "875","1k",
};

static const char* cmpOptions[] =
{
    "-2","-1 2/3","-1 1/3","-1","-2/3","-1/3","0","+1/3","+2/3","+1",
    "+1 1/3","+1 2/3","+2",
};

static const char* isoOptions[] =
{
    "1","3","4","5","6","8","10","12","16","20","25","32","40","50","64",
    "80","100","125","160","200","250","320","400","500","640","800","850",
    "1000","1250","1600","2000","2500","3200",
};

static const char* spdOptions[] =
{
    "1h","45m","30m","23m","15m","12m","8m","6m","4m","3m","2m","1.5m","1m",
    "45s","30s","22.5s","15s","12s","8s","6s","4s","3s","2s","1.5s","1s",
    "3/4s","1/2s","1/3s","1/4s","1/6s","1/8s","1/12s","1/15s","1/22s",
    "1/30s","1/45s","1/60s","1/90s","1/125s","1/180s","1/250s","1/375s",
    "1/500s","1/750s","1/1000s","1/1500s","1/2000s","1/3000s","1/4000s",
    "1/6000s","1/8000s",
};

/* ------------------------------------------------------------------------
 * Menu / button tables
 * ------------------------------------------------------------------------
 * There used to be a dedicated S1 "main screen" for ISO/Cmp/f//Spd-lock/
 * PROG, with the shooting screens (C1/A1/Z1/F1/F2) only showing f/Spd as
 * plain read-outs. That's gone: every shooting screen now carries its own
 * copy of those controls via SHOOTING_TAIL below, so you can meter *and*
 * set exposure without leaving the screen you're shooting from. The tail
 * is always appended last, in the same fixed order (ISO, f/, Spd, Cmp) -
 * iso_idx()/fstop_idx()/spd_idx()/cmp_idx() locate them from the end of
 * whichever screen's button_count, so this logic doesn't have to be
 * duplicated per screen.
 *
 * f/-locked -> Spd-locked -> PROG -> ... cycles on Enter while f/ or Spd
 * itself is selected (same as the original S1 screen's "either cell
 * advances the cycle" behavior) - there's no separate Priority field, since
 * an empty cell whose only content is a border was worse than just letting
 * the two fields it actually controls double as the trigger. */
#define SHOOTING_TAIL \
    /* ISO: Enter toggles Auto-ISO; Up/Down edits it manually otherwise. \
     * Lives in the bottom-left corner, freed up by shrinking the exposure \
     * bar (see disp_panel_redraw()'s EXPOSURE_BAR_* constants) - values \
     * >=1000 are abbreviated with a "k" suffix (matching fstOptions' own \
     * "1k") so e.g. "3200" doesn't run close to that corner's edge. */ \
    { RECT_XYWH(0,48,40,16),   "ISO", "", TEXT_ALIGN_LEFT, true, false }, \
    /* f/: Up/Down-editable only while priority_mode has it locked. */ \
    { RECT_XYWH(80,16,48,16),  "f/",  "", TEXT_ALIGN_LEFT, true, false }, \
    /* Spd: Up/Down-editable only while priority_mode has it locked. */ \
    { RECT_XYWH(80,32,48,16),  "Spd", "", TEXT_ALIGN_LEFT, true, false }, \
    /* Cmp: always directly editable. Lives in the bottom-right corner, \
     * freed up the same way as ISO's corner. */ \
    { RECT_XYWH(88,48,40,16),  "Cmp", "", TEXT_ALIGN_LEFT, true, false }

static const button_t S2Buttons[] =
{
    /* "CT" not "Col.Temp." - at this box's full 128px width, the longer
     * label left ~zero gap before the value, running them together. */
    { RECT_XYWH(0,32,128,16), "CT", "K", TEXT_ALIGN_LEFT, true, false },
};

/* Screen-name label - purely decorative (not selectable, no value), so it
 * doesn't need to live in SHOOTING_TAIL or affect iso_idx()/fstop_idx()/
 * spd_idx()/cmp_idx(). Sits in row2's left cell, which SHOOTING_TAIL
 * leaves empty now that ISO moved down into the bottom-left corner. */
#define MODE_LABEL(name) { RECT_XYWH(0,32,48,16), name, NULL, TEXT_ALIGN_CENTER, false, true }

static const button_t C1Buttons[] =
{
    { RECT_XYWH(0,0,64,16),  "EV", "", TEXT_ALIGN_LEFT, true,  true },
    { RECT_XYWH(64,0,64,16), "CT", "", TEXT_ALIGN_LEFT, false, true },
    MODE_LABEL("CONT"),
    SHOOTING_TAIL,
};

static const button_t A1Buttons[] =
{
    { RECT_XYWH(0,0,40,16),  "L", "", TEXT_ALIGN_LEFT, true, true },
    { RECT_XYWH(40,0,40,16), "H", "", TEXT_ALIGN_LEFT, true, true },
    { RECT_XYWH(80,0,48,16), "\xce\x94", "", TEXT_ALIGN_LEFT, false, true }, /* "Δ" */
    MODE_LABEL("AVRG"),
    SHOOTING_TAIL,
};

static const button_t Z1Buttons[] =
{
    { RECT_XYWH(0,0,40,16),  "1EV", "", TEXT_ALIGN_LEFT, true,  true },
    { RECT_XYWH(40,0,40,16), "2EV", "", TEXT_ALIGN_LEFT, true,  true },
    { RECT_XYWH(80,0,48,16), "CT",  "", TEXT_ALIGN_LEFT, false, true },
    MODE_LABEL("ZONE"),
    SHOOTING_TAIL,
};

static const button_t F1Buttons[] =
{
    { RECT_XYWH(0,0,64,16),  "EV", "", TEXT_ALIGN_LEFT, true, true },
    /* "R" reads as a ratio ("4:1"), not a bare number, so the ":1" suffix
     * is baked into the value text (see the F1 branch in
     * disp_panel_redraw()) rather than a separate box - a standalone,
     * never-selectable ":1" button left the selection border wrapping only
     * the numerator when R was selected, visually severing it from its
     * own suffix. */
    { RECT_XYWH(64,0,64,16), "R",  "", TEXT_ALIGN_LEFT, true, true },
    MODE_LABEL("FLS1"),
    SHOOTING_TAIL,
};

static const button_t F2Buttons[] =
{
    { RECT_XYWH(0,0,40,16),  "\xce\x94", "", TEXT_ALIGN_LEFT, false, true }, /* "Δ" */
    { RECT_XYWH(40,0,44,16), "t.1", "", TEXT_ALIGN_LEFT, true, true },
    { RECT_XYWH(84,0,44,16), "t.5", "", TEXT_ALIGN_LEFT, true, true },
    MODE_LABEL("FLS2"),
    SHOOTING_TAIL,
};

static const menu_t MENUS[] =
{
    { S2Buttons, ARRAY_LEN(S2Buttons) },
    { C1Buttons, ARRAY_LEN(C1Buttons) },
    { A1Buttons, ARRAY_LEN(A1Buttons) },
    { Z1Buttons, ARRAY_LEN(Z1Buttons) },
    { F1Buttons, ARRAY_LEN(F1Buttons) },
    { F2Buttons, ARRAY_LEN(F2Buttons) },
};

enum
{
    MENU_S2,
    MENU_C1,
    MENU_A1,
    MENU_Z1,
    MENU_F1,
    MENU_F2,
    MENU_COUNT
};

/* f/-locked (aperture-priority) / Spd-locked (shutter-priority) / PROG
 * (neither locked - the meter picks both), same idea as a camera's A/S/P
 * mode dial. One global choice shared by every shooting screen, cycled via
 * the Priority field of SHOOTING_TAIL. */
enum
{
    PRIORITY_APERTURE,
    PRIORITY_SHUTTER,
    PRIORITY_PROGRAM
};

/* C1/A1/Z1/F1/F2 are the "photo-taking" screens (you're composing/metering
 * a shot); the tiny horizon indicator, and the shared Priority/ISO/f//Spd/
 * Cmp controls, only apply on one of these. */
static bool disp_panel_is_shooting_menu(int menu_index)
{
    return menu_index >= MENU_C1 && menu_index <= MENU_F2;
}

/* ------------------------------------------------------------------------
 * disp_panel_t
 * ------------------------------------------------------------------------ */

struct disp_panel_s
{
    fb_t         fb;
    bool         dirty;

    int          menu_index;
    const menu_t* current_menu;
    int          selected;
    int          active_menu;
    int          active_button;

    int          priority_mode; /* PRIORITY_APERTURE/SHUTTER/PROGRAM */
    bool         iso_auto; /* Auto-ISO - independent of priority_mode, same as on a real camera */

    int          fst_index;
    int          cmp_index;
    int          iso_index;
    int          spd_index;

    int          arrow_position;
    bool         arrow_left_overflow;
    bool         arrow_right_overflow;
    bool         show_arrow;

    /* Raw sensor reading for F1/F2, in EV @ ISO 100. */
    float meterEv100;

    /* Camera roll angle for the LVL horizon indicator, in degrees. */
    float rollDeg;

    float evVal, evVal1, evVal2, evValDelta;
    float f1t, f2t, ftDelta;
    int   lsVal, usVal, vsVal;
    int   rVal, gVal, bVal; /* rVal doubles as the "R" in F1/F2's shared R:1 flash:ambient ratio */
    int   colorR;          /* S2 swatch's red channel - kept separate from rVal, which F1/F2 read as the flash ratio */
    float ctVal;
};

/* Locates SHOOTING_TAIL's fields from the end of the current menu's
 * button array, so this doesn't need duplicating per shooting screen -
 * only valid while disp_panel_is_shooting_menu(panel->menu_index). */
static int iso_idx(const disp_panel_t* panel)      { return panel->current_menu->button_count - 4; }
static int fstop_idx(const disp_panel_t* panel)    { return panel->current_menu->button_count - 3; }
static int spd_idx(const disp_panel_t* panel)      { return panel->current_menu->button_count - 2; }
static int cmp_idx(const disp_panel_t* panel)      { return panel->current_menu->button_count - 1; }

/* forward decls */
static void disp_panel_redraw(disp_panel_t* panel);
static bool disp_panel_is_selectable(const disp_panel_t* panel, int index);
static void disp_panel_recompute(disp_panel_t* panel);
static void disp_panel_move_arrow(disp_panel_t* panel, int dx);
static void disp_panel_derive_color_from_ct(disp_panel_t* panel);
static void disp_panel_set_menu_ex(disp_panel_t* panel, int menu, bool select_last);

static uint8_t clamp_u8_int(int v)
{
    if (v < 0) return 0;
    if (v > 255) return 255;
    return (uint8_t)v;
}

/* ------------------------------------------------------------------------
 * Small drawing helpers (wrap gfx_fb)
 * ------------------------------------------------------------------------ */

static int32_t text_width(const char* txt)
{
    return fb_text_width(txt);
}

/* spdOptions' sub-1-second entries are written "1/Ns" ("1/8000s", 7 chars). */
static const char* format_spd_display(const char* raw, char* buf, size_t buf_size)
{
    size_t len = strlen(raw);
    if (len > 3 && raw[0] == '1' && raw[1] == '/' && raw[len - 1] == 's')
    {
        size_t mid_len = len - 3; /* strip leading "1/" and trailing "s" */
        if (mid_len < buf_size)
        {
            memcpy(buf, raw + 2, mid_len);
            buf[mid_len] = '\0';
            return buf;
        }
    }
    return raw;
}

static void draw_rect_border(fb_t* fb, fb_area_t area, fb_color_t color)
{
    fb_draw_rect_border(fb, area, color);
}

static void draw_text(fb_t* fb, int32_t x, int32_t y, fb_color_t color, const char* text)
{
    fb_draw_text(fb, x, y, color, text);
}

static void draw_line(fb_t* fb, int32_t x1, int32_t y1, int32_t x2, int32_t y2, fb_color_t color)
{
    fb_draw_line(fb, x1, y1, x2, y2, color);
}

static void draw_triangle(fb_t* fb, fb_point_t p0, fb_point_t p1, fb_point_t p2, fb_color_t color)
{
    fb_draw_triangle(fb, p0, p1, p2, color);
}

/* The "Δ" (delta, A1/F2's spot-reading difference) is outside ASCII. */
#define MINUS_GLYPH_W 4
#define MINUS_GAP     2
#define TRIANGLE_W    7
#define DELTA_GLYPH_W        TRIANGLE_W
#define FT_DELTA_GLYPH_W     (MINUS_GLYPH_W + MINUS_GAP + TRIANGLE_W)

static bool is_delta_marker(const char* text)
{
    return text && (unsigned char)text[0] == 0xCE && (unsigned char)text[1] == 0x94;
}

static void draw_delta_triangle(fb_t* fb, int32_t x, int32_t y, fb_color_t color)
{
    fb_point_t top   = { x + 3, y };
    fb_point_t left  = { x,     y + 7 };
    fb_point_t right = { x + 6, y + 7 };
    draw_line(fb, top.x, top.y, left.x, left.y, color);
    draw_line(fb, top.x, top.y, right.x, right.y, color);
    draw_line(fb, left.x, left.y, right.x, right.y, color);
}

static void draw_delta_icon(fb_t* fb, int32_t x, int32_t y, fb_color_t color)
{
    draw_delta_triangle(fb, x, y, color);
}

static void draw_ft_delta_icon(fb_t* fb, int32_t x, int32_t y, fb_color_t color)
{
    int32_t minus_y = y + 3;
    draw_line(fb, x, minus_y, x + MINUS_GLYPH_W - 1, minus_y, color);
    draw_delta_triangle(fb, x + MINUS_GLYPH_W + MINUS_GAP, y, color);
}

static void draw_label(fb_t* fb, int32_t x, int32_t y,
                       fb_color_t color, const char* text, bool ft_delta)
{
    if (is_delta_marker(text))
        (ft_delta ? draw_ft_delta_icon : draw_delta_icon)(fb, x, y, color);
    else
        draw_text(fb, x, y, color, text);
}

/* ------------------------------------------------------------------------
 * Colors
 * ------------------------------------------------------------------------ */

#define COLOR_WHITE  FB_COLOR_WHITE
#define COLOR_BLACK  FB_COLOR_BLACK
#define COLOR_CYAN   FB_COLOR_CYAN
#define COLOR_YELLOW FB_COLOR_YELLOW
#define COLOR_GREEN  FB_COLOR_GREEN

/* ------------------------------------------------------------------------
 * Public API
 * ------------------------------------------------------------------------ */

disp_panel_t* disp_panel_create(void)
{
    /* Seeds jitter_reading()'s rand() calls so the desktop build's
     * simulated readings vary run to run instead of replaying the same
     * fixed sequence every launch. */
    static bool rng_seeded = false;
    if (!rng_seeded) { srand((unsigned)time(NULL)); rng_seeded = true; }

    disp_panel_t* panel = (disp_panel_t*)calloc(1, sizeof(disp_panel_t));
    if (!panel) return NULL;

    panel->menu_index    = 0;
    panel->current_menu  = &MENUS[0];
    panel->selected      = 0;
    panel->active_menu   = -1;
    panel->active_button = -1;
    panel->iso_auto      = false; /* manual ISO by default, like a real camera */
    panel->priority_mode = PRIORITY_APERTURE;

    panel->arrow_position       = 64;
    panel->arrow_left_overflow  = false;
    panel->arrow_right_overflow = false;
    panel->show_arrow           = true;

    panel->meterEv100 = 12.0f; /* ~overcast daylight, a reasonable power-on default */
    panel->rollDeg = 0.0f;

    panel->evVal = 12.0f;
    panel->evVal1 = 11.0f;
    panel->evVal2 = 13.0f;
    panel->evValDelta = panel->evVal2 - panel->evVal1;
    panel->f1t = 1.2f; /* t.1 (10% threshold) - always >= f2t/t.5 below */
    panel->f2t = 1.1f;
    panel->ftDelta = panel->f1t - panel->f2t; /* magnitude - display adds the "-" */
    panel->rVal = 1; /* 1:1 = flash matches ambient, no boost - unrelated to colorR below */
    panel->ctVal = 5500.0f; /* ~daylight, a reasonable power-on default for S2 too */
    disp_panel_derive_color_from_ct(panel); /* fills lsVal/usVal/vsVal/colorR/gVal/bVal */

    disp_panel_recompute(panel);
    return panel;
}

void disp_panel_destroy(disp_panel_t* panel)
{
    free(panel);
}

const uint16_t* disp_panel_framebuffer(const disp_panel_t* panel)
{
    return panel ? panel->fb.pixels : NULL;
}

bool disp_panel_is_dirty(const disp_panel_t* panel)
{
    return panel ? panel->dirty : false;
}

void disp_panel_clear_dirty(disp_panel_t* panel)
{
    if (panel) panel->dirty = false;
}

int disp_panel_get_selected(const disp_panel_t* panel)
{
    return panel ? panel->selected : -1;
}

/* ------------------------------------------------------------------------
 * Selection / navigation  (direct port of MoveSelection / SelectCell)
 * ------------------------------------------------------------------------ */

static bool disp_panel_is_selectable(const disp_panel_t* panel, int index)
{
    return index >= 0 &&
           index < panel->current_menu->button_count &&
           panel->current_menu->buttons[index].selectable;
}

void disp_panel_select_cell(disp_panel_t* panel, int index)
{
    if (!panel) return;
    if (index >= 0 &&
        index < panel->current_menu->button_count &&
        panel->current_menu->buttons[index].selectable)
    {
        panel->selected = index;
        disp_panel_redraw(panel);
    }
}

void disp_panel_move_selection(disp_panel_t* panel, int dx, int dy)
{
    (void)dy;
    if (!panel || dx == 0) return;

    int next = panel->selected + ((dx > 0) ? 1 : -1);

    /* moving forward past last button */
    if (next >= panel->current_menu->button_count)
    {
        if (panel->menu_index < ARRAY_LEN(MENUS) - 1) disp_panel_set_menu(panel, panel->menu_index + 1);
        return;
    }

    /* moving backward before first button */
    if (next < 0)
    {
        if (panel->menu_index > 0) disp_panel_set_menu_ex(panel, panel->menu_index - 1, true);
        return;
    }

    /* skip non-selectable buttons */
    while (next >= 0 &&
           next < panel->current_menu->button_count &&
           !disp_panel_is_selectable(panel, next))
    {
        next += (dx > 0) ? 1 : -1;
    }

    /* reached edge after skipping */
    if (next >= panel->current_menu->button_count)
    {
        if (panel->menu_index < ARRAY_LEN(MENUS) - 1) disp_panel_set_menu(panel, panel->menu_index + 1);
        return;
    }

    if (next < 0)
    {
        if (panel->menu_index > 0) disp_panel_set_menu_ex(panel, panel->menu_index - 1, true);
        return;
    }

    panel->selected = next;
    disp_panel_redraw(panel);
}

/* select_last picks the last selectable field instead of the first - used
 * when arriving at a menu by stepping backward off the previous one, so
 * e.g. Left off C1's first field lands on S2's one field rather than
 * jumping back to its first, which would make Left feel like it skips
 * around instead of stepping backward. */
static void disp_panel_set_menu_ex(disp_panel_t* panel, int menu, bool select_last)
{
    if (!panel) return;
    if (menu >= 0 && menu < ARRAY_LEN(MENUS))
    {
        panel->menu_index = menu;
        panel->current_menu = &MENUS[menu];

        if (select_last)
        {
            panel->selected = panel->current_menu->button_count - 1;
            while (panel->selected >= 0 && !panel->current_menu->buttons[panel->selected].selectable)
                panel->selected--;
            if (panel->selected < 0)
                panel->selected = 0;
        }
        else
        {
            panel->selected = 0;
            while (panel->selected < panel->current_menu->button_count &&
                   !panel->current_menu->buttons[panel->selected].selectable)
            {
                panel->selected++;
            }
            if (panel->selected >= panel->current_menu->button_count)
                panel->selected = 0;
        }

        panel->active_menu = -1;
        panel->active_button = -1;
        disp_panel_recompute(panel);
    }
}

void disp_panel_set_menu(disp_panel_t* panel, int menu)
{
    disp_panel_set_menu_ex(panel, menu, false);
}

/* ------------------------------------------------------------------------
 * Simulated readings  (desktop stand-in for the real photodiode/color
 * sensor - Enter on a readout field "takes a reading" the way pressing
 * the trigger on a real spot/flash/color meter would.)
 * ------------------------------------------------------------------------ */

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

/* Derives the RGB swatch and L*u*v* from panel->ctVal via real colorimetry
 * (lm_cct_to_rgb, lm_cct_to_uv) rather than storing independent fake
 * numbers: L* rides the ambient EV (brighter scene -> lighter reading,
 * roughly); u* and v* come from the CCT's chromaticity relative to the
 * D65 "white" reference. Called both at startup (so the very first frame
 * is already self-consistent) and after each simulated reading. */
static void disp_panel_derive_color_from_ct(disp_panel_t* panel)
{
    int r, g, b;
    lm_cct_to_rgb(panel->ctVal, &r, &g, &b);
    panel->colorR = r;
    panel->gVal = g;
    panel->bVal = b;

    float frac = (panel->meterEv100 + 2.0f) / 20.0f; /* ~[-2,18] EV -> ~[0,1] */
    if (frac < 0.001f) frac = 0.001f;
    if (frac > 1.0f) frac = 1.0f;
    float L_star = 116.0f * cbrtf(frac) - 16.0f;
    if (L_star < 0.0f) L_star = 0.0f;

    float u_prime, v_prime;
    lm_cct_to_uv(panel->ctVal, &u_prime, &v_prime);

    float u_star, v_star;
    lm_luv_star(u_prime, v_prime, 0.1978f, 0.4683f /* D65 */, L_star, &u_star, &v_star);

    panel->lsVal = (int)lroundf(L_star);
    panel->usVal = (int)lroundf(u_star);
    panel->vsVal = (int)lroundf(v_star);
}

/* S2's "take a color reading" - simulates a new ambient CCT and re-derives
 * everything from it. */
static void disp_panel_take_color_reading(disp_panel_t* panel)
{
    panel->ctVal = jitter_reading(panel->ctVal, 800.0f, 2000.0f, 10000.0f);
    disp_panel_derive_color_from_ct(panel);
}

void disp_panel_activate_selected(disp_panel_t* panel)
{
    if (!panel) return;
    if (disp_panel_is_shooting_menu(panel->menu_index))
    {
        /* Priority: f/-locked -> Spd-locked -> PROG -> ... one 3-position
         * cycle shared by every shooting screen, same idea as a camera's
         * A/S/P mode dial. Either f/ or Spd advances it on Enter - there's
         * no separate Priority field for this. */
        if (panel->selected == fstop_idx(panel) || panel->selected == spd_idx(panel))
        {
            panel->priority_mode = (panel->priority_mode + 1) % 3;
        }
        /* Auto-ISO: independent on/off, same as a real camera's Auto-ISO
         * being separate from its P/A/S/M dial. */
        else if (panel->selected == iso_idx(panel))
        {
            panel->iso_auto = !panel->iso_auto;
        }
    }

    /* Take a reading on whichever field is selected, for the menus whose
     * readout cells were made selectable above - the desktop-build
     * equivalent of pressing the meter's trigger while aimed at that
     * field's subject. */
    switch (panel->menu_index)
    {
    case MENU_S2:
        if (panel->selected == 0) disp_panel_take_color_reading(panel);
        break;
    case MENU_C1:
        if (panel->selected == 0) panel->evVal = jitter_reading(panel->evVal, 1.5f, -2.0f, 18.0f);
        break;
    case MENU_A1:
    case MENU_Z1:
        /* A1 and Z1 read/write the same shadow (evVal1) and highlight
         * (evVal2) spot readings - take it on either screen and both the
         * average and the zone placement pick it up. */
        if (panel->selected == 0) panel->evVal1 = jitter_reading(panel->evVal1, 1.5f, -2.0f, 18.0f);
        else if (panel->selected == 1) panel->evVal2 = jitter_reading(panel->evVal2, 1.5f, -2.0f, 18.0f);
        break;
    case MENU_F1:
        panel->meterEv100 = (panel->selected == 0)
            ? jitter_reading(panel->meterEv100, 1.5f, -2.0f, 18.0f) : panel->meterEv100;
        break;
    case MENU_F2:
        /* t.1/t.5 are decay times for the same pop - t.1 (time above 10%
         * of peak) is always *strictly* longer than t.5 (time above 50%
         * of peak): a real flash's output decays smoothly, so the two
         * thresholds can never be crossed by the same instant, unlike an
         * idealized step-function discharge. Enforce a minimum gap (not
         * just non-crossing) so a re-triggered single field can't collapse
         * the two onto the same value - matching FT_GAP_MIN to the "%.1f"
         * display precision means the delta never rounds to "0.0" either. */
        if (panel->selected == 1)
        {
            panel->f1t = fmaxf(jitter_reading(panel->f1t, 0.4f, 0.1f, 5.0f), panel->f2t + FT_GAP_MIN);
        }
        else if (panel->selected == 2)
        {
            panel->f2t = fmaxf(fminf(jitter_reading(panel->f2t, 0.4f, 0.1f, 5.0f), panel->f1t - FT_GAP_MIN), 0.1f);
        }
        break;
    default:
        break;
    }

    disp_panel_recompute(panel);
}

/* ------------------------------------------------------------------------
 * Arrow control  (direct port of MoveArrow / OnArrowTimer)
 * ------------------------------------------------------------------------ */

static void disp_panel_move_arrow(disp_panel_t* panel, int dx)
{
    panel->arrow_position += dx;

    panel->arrow_left_overflow = false;
    panel->arrow_right_overflow = false;

    if (panel->arrow_position < EXPOSURE_CLAMP_LEFT)
    {
        panel->arrow_left_overflow = true;
        panel->arrow_position = EXPOSURE_CLAMP_LEFT;
    }

    if (panel->arrow_position > EXPOSURE_CLAMP_RIGHT)
    {
        panel->arrow_right_overflow = true;
        panel->arrow_position = EXPOSURE_CLAMP_RIGHT;
    }
}

/* Drives the blinking arrow / OVR / UDR indicator from how far the
 * displayed f//Spd combo is from the metered target, in stops. Positive
 * error moves the arrow right (combo lets in more light than metered). */
static void disp_panel_set_arrow_from_error(disp_panel_t* panel, float error_stops)
{
    panel->arrow_position = EXPOSURE_CENTER;
    if (!isfinite(error_stops)) error_stops = 0.0f;
    if (error_stops < -100.0f) error_stops = -100.0f;
    if (error_stops > 100.0f) error_stops = 100.0f;
    disp_panel_move_arrow(panel, (int)lroundf(error_stops * EXPOSURE_PX_PER_STOP));
}

void disp_panel_blink_tick(disp_panel_t* panel)
{
    if (!panel) return;
    if (panel->arrow_left_overflow || panel->arrow_right_overflow)
    {
        panel->show_arrow = !panel->show_arrow;
        disp_panel_redraw(panel);
    }
}

/* ------------------------------------------------------------------------
 * Value setters  (each mirrors one Set*() call + Refresh())
 * ------------------------------------------------------------------------ */

/* These feed the exposure calculation for whichever menu reads them, so
 * they recompute the suggested f//Spd and the error indicator. */
void disp_panel_set_meter_ev100(disp_panel_t* panel, float value)  { if (!panel || !isfinite(value)) return; panel->meterEv100 = value;  disp_panel_recompute(panel); }
void disp_panel_set_ev_val(disp_panel_t* panel, float value)       { if (!panel || !isfinite(value)) return; panel->evVal = value;       disp_panel_recompute(panel); }
void disp_panel_set_ev_val1(disp_panel_t* panel, float value)      { if (!panel || !isfinite(value)) return; panel->evVal1 = value;      disp_panel_recompute(panel); }
void disp_panel_set_ev_val2(disp_panel_t* panel, float value)      { if (!panel || !isfinite(value)) return; panel->evVal2 = value;      disp_panel_recompute(panel); }
void disp_panel_set_f1t(disp_panel_t* panel, float value)          { if (!panel || !isfinite(value)) return; panel->f1t = value;         disp_panel_recompute(panel); }
void disp_panel_set_f2t(disp_panel_t* panel, float value)          { if (!panel || !isfinite(value)) return; panel->f2t = value;         disp_panel_recompute(panel); }
void disp_panel_set_r_val(disp_panel_t* panel, int value)          { if (!panel) return; panel->rVal = (value < 1) ? 1 : value;        disp_panel_recompute(panel); }

/* Pure read-outs / display-only fields - no exposure calc depends on them. */
void disp_panel_set_ev_val_delta(disp_panel_t* panel, float value) { if (!panel || !isfinite(value)) return; panel->evValDelta = value;  disp_panel_redraw(panel); }
void disp_panel_set_ft_delta(disp_panel_t* panel, float value)     { if (!panel || !isfinite(value)) return; panel->ftDelta = value;     disp_panel_redraw(panel); }
void disp_panel_set_ls_val(disp_panel_t* panel, int value)         { if (!panel) return; panel->lsVal = value;       disp_panel_redraw(panel); }
void disp_panel_set_us_val(disp_panel_t* panel, int value)         { if (!panel) return; panel->usVal = value;       disp_panel_redraw(panel); }
void disp_panel_set_vs_val(disp_panel_t* panel, int value)         { if (!panel) return; panel->vsVal = value;       disp_panel_redraw(panel); }
void disp_panel_set_g_val(disp_panel_t* panel, int value)          { if (!panel) return; panel->gVal = value;        disp_panel_redraw(panel); }
void disp_panel_set_b_val(disp_panel_t* panel, int value)          { if (!panel) return; panel->bVal = value;        disp_panel_redraw(panel); }
void disp_panel_set_ct_val(disp_panel_t* panel, float value)       { if (!panel || !isfinite(value)) return; panel->ctVal = value;       disp_panel_redraw(panel); }

/* LVL is a cosmetic display, not part of the exposure engine - just redraw. */
void disp_panel_set_roll_deg(disp_panel_t* panel, float degrees)   { if (!panel || !isfinite(degrees)) return; panel->rollDeg = degrees;   disp_panel_redraw(panel); }

/* ------------------------------------------------------------------------
 * Exposure engine - the actual "light meter" math.
 * ------------------------------------------------------------------------ */

void disp_panel_adjust_selected(disp_panel_t* panel, int dir)
{
    if (!panel || dir == 0) return;

    /* F1's flash:ambient ratio (R) is the one shooting-screen field with
     * real adjustable options outside SHOOTING_TAIL - Up/Down doubles/
     * halves it in whole stops (1:1, 2:1, 4:1, ...), matching how
     * extra_stops derives from it via log2() in disp_panel_recompute(). */
    if (panel->menu_index == MENU_F1 && panel->selected == 1)
    {
        int base = (panel->rVal < 1) ? 1 : panel->rVal;
        int r = (dir > 0) ? base * 2 : base / 2;
        if (r < 1) r = 1;
        if (r > 64) r = 64;
        panel->rVal = r;
        disp_panel_recompute(panel);
        return;
    }

    if (disp_panel_is_shooting_menu(panel->menu_index))
    {
        int* index = NULL;
        int count = 0;

        if (panel->selected == fstop_idx(panel))
        {
            /* f/ - Up/Down always edits it directly, same as touching the
             * dial on a real camera: locks aperture-priority first if
             * PROG or shutter-priority had it computed instead, so the
             * edit isn't immediately overwritten by the next recompute. */
            panel->priority_mode = PRIORITY_APERTURE;
            index = &panel->fst_index; count = ARRAY_LEN(fstOptions);
        }
        else if (panel->selected == spd_idx(panel))
        {
            /* Spd - same deal, locks shutter-priority. */
            panel->priority_mode = PRIORITY_SHUTTER;
            index = &panel->spd_index; count = ARRAY_LEN(spdOptions);
        }
        else if (panel->selected == iso_idx(panel))
        {
            /* ISO - editable unless Auto-ISO is on */
            if (!panel->iso_auto) { index = &panel->iso_index; count = ARRAY_LEN(isoOptions); }
        }
        else if (panel->selected == cmp_idx(panel))
        {
            /* Cmp - always editable */
            index = &panel->cmp_index; count = ARRAY_LEN(cmpOptions);
        }

        if (index)
        {
            int next = *index + dir;
            if (next < 0) next = 0;
            if (next >= count) next = count - 1;
            *index = next;
            disp_panel_recompute(panel);
        }
    }
}

static void disp_panel_recompute(disp_panel_t* panel)
{
    if (panel->menu_index == MENU_S2)
    {
        /* S2 is a pure colorimeter read-out; nothing to derive */
        disp_panel_redraw(panel);
        return;
    }

    float source_ev100;
    float extra_stops = 0.0f;

    switch (panel->menu_index)
    {
    case MENU_C1:
        source_ev100 = panel->evVal;
        break;
    case MENU_A1:
        /* Average metering: split the difference between a shadow (L) and
         * highlight (H) spot reading. */
        panel->evValDelta = panel->evVal2 - panel->evVal1;
        source_ev100 = (panel->evVal1 + panel->evVal2) / 2.0f;
        break;
    case MENU_Z1:
        /* Ansel Adams zone system: evVal1/evVal2 are shadow/highlight
         * spot readings (same L/H convention as A1). A straight meter
         * reading places whatever it sees at Zone V (18% gray); to keep
         * shadow detail we instead expose for the shadow reading placed
         * two stops down, at Zone III, and let the highlight fall where
         * it may (evVal2 stays on screen so you can see the resulting
         * spread and back off if it's blowing out). */
        source_ev100 = panel->evVal1;
        extra_stops = 2.0f;
        break;
    case MENU_F1:
        /* R is the flash:ambient lighting ratio's left-hand side, e.g. a
         * "4" for a 4:1 ratio - convert from that linear ratio to stops
         * (4:1 = 2 stops) rather than treating the number as stops. */
        source_ev100 = panel->meterEv100;
        extra_stops = log2f(fmaxf((float)panel->rVal, 1.0f));
        break;
    case MENU_F2:
        /* F2 is page 2 of the *same* single-flash reading as F1 (not a
         * second flash source - multi-pop "open flash" metering is a
         * real but niche studio technique, not something a general
         * handheld meter should assume) - so it computes exposure
         * identically to F1. t.1/t.5 are supplementary duration readouts
         * for that one pop; Δ is just their difference for reference and
         * doesn't feed the exposure math - flash meters integrate total
         * light output, which is already captured by meterEv100
         * regardless of the pop's duration. */
        panel->ftDelta = panel->f1t - panel->f2t; /* magnitude - display adds the "-" */
        source_ev100 = panel->meterEv100;
        extra_stops = log2f(fmaxf((float)panel->rVal, 1.0f));
        break;
    default:
        source_ev100 = panel->meterEv100;
        break;
    }

    float cmp = lm_parse_stop_token(cmpOptions[panel->cmp_index]);

    /* Auto-ISO: prefer ISO 100 and only raise it as far as needed to reach
     * a sensible f/8 @ 1/60s combo at this screen's metered light level -
     * same "anchor on a sane default, adapt only if it doesn't fit"
     * strategy as PROG, so the two auto features behave alike. Shared by
     * every shooting screen now, so it reads whichever source_ev100/
     * extra_stops that screen just derived above, not always meterEv100. */
    if (panel->iso_auto)
    {
        float base_ev = lm_ev_from_aperture_shutter(8.0f, 1.0f / 60.0f);
        float needed_iso = 100.0f * exp2f(base_ev - source_ev100 - extra_stops - cmp);
        if (needed_iso < 100.0f) needed_iso = 100.0f;
        panel->iso_index = lm_nearest_option(isoOptions, ARRAY_LEN(isoOptions), needed_iso, 1);
    }

    float iso = lm_parse_stop_token(isoOptions[panel->iso_index]);
    float target_ev = lm_ev_at_iso(source_ev100, iso) + cmp + extra_stops;

    if (panel->priority_mode == PRIORITY_PROGRAM)
    {
        /* PROG: anchor on a nominal "safe handheld" shutter speed and
         * derive aperture from it; if that aperture falls outside the
         * lens's range, clamp it and let shutter absorb the rest -
         * shutter-priority pinned near a sensible default, but adapts in
         * extreme light instead of driving the aperture off the end of
         * its range. */
        const float safe_shutter = 1.0f / 60.0f;
        float n = lm_aperture_from_ev_shutter(target_ev, safe_shutter);
        float n_min = lm_parse_stop_token(fstOptions[0]);
        float n_max = lm_parse_stop_token(fstOptions[ARRAY_LEN(fstOptions) - 1]);
        if (n < n_min) n = n_min;
        if (n > n_max) n = n_max;
        panel->fst_index = lm_nearest_option(fstOptions, ARRAY_LEN(fstOptions), n, 1);

        float actual_n = lm_parse_stop_token(fstOptions[panel->fst_index]);
        float t = lm_shutter_from_ev_aperture(target_ev, actual_n);
        panel->spd_index = lm_nearest_option(spdOptions, ARRAY_LEN(spdOptions), t, 1);
    }
    else if (panel->priority_mode == PRIORITY_SHUTTER)
    {
        float t = lm_parse_stop_token(spdOptions[panel->spd_index]);
        float n = lm_aperture_from_ev_shutter(target_ev, t);
        panel->fst_index = lm_nearest_option(fstOptions, ARRAY_LEN(fstOptions), n, 1);
    }
    else
    {
        float n = lm_parse_stop_token(fstOptions[panel->fst_index]);
        float t = lm_shutter_from_ev_aperture(target_ev, n);
        panel->spd_index = lm_nearest_option(spdOptions, ARRAY_LEN(spdOptions), t, 1);
    }

    float actual_ev = lm_ev_from_aperture_shutter(
        lm_parse_stop_token(fstOptions[panel->fst_index]),
        lm_parse_stop_token(spdOptions[panel->spd_index]));

    disp_panel_set_arrow_from_error(panel, actual_ev - target_ev);
    disp_panel_redraw(panel);
}

/* ------------------------------------------------------------------------
 * Tiny artificial-horizon roll indicator, overlaid on the shooting screens
 * ------------------------------------------------------------------------ */

static void disp_panel_draw_horizon(disp_panel_t* panel, fb_t* fb)
{
    const int32_t cx = PANEL_W / 2;
    const int32_t cy = PANEL_H / 2;

    bool vertical = fabsf(panel->rollDeg) > 45.0f;
    float effective_deg = vertical
        ? panel->rollDeg - copysignf(90.0f, panel->rollDeg)
        : panel->rollDeg;

    float base_deg = vertical ? -90.0f : 0.0f;

    /* Fixed reference ray, left-side-only - what "level" looks like. */
    {
        float rad = DEG2RAD(base_deg);
        float sx = -cosf(rad), sy = -sinf(rad);
        int32_t x1 = cx + (int32_t)lroundf(sx * 3.0f);
        int32_t y1 = cy + (int32_t)lroundf(sy * 3.0f);
        int32_t x2 = cx + (int32_t)lroundf(sx * 9.0f);
        int32_t y2 = cy + (int32_t)lroundf(sy * 9.0f);
        draw_line(fb, x1, y1, x2, y2, COLOR_WHITE);
    }

    /* Rotating needle - the actual tilt reading, single ray from the pivot. */
    {
        float rad = DEG2RAD(base_deg + effective_deg);
        float sx = -cosf(rad), sy = -sinf(rad);
        int32_t x2 = cx + (int32_t)lroundf(sx * 10.0f);
        int32_t y2 = cy + (int32_t)lroundf(sy * 10.0f);
        draw_line(fb, cx, cy, x2, y2, COLOR_YELLOW);
    }

    /* 15-degree graduation fan around the reference direction. */
    for (int deg = -90; deg <= 90; deg += 15)
    {
        if (deg == 0) continue;

        float rad = DEG2RAD(base_deg + (float)deg);
        float sx = -cosf(rad), sy = -sinf(rad);
        int32_t x1 = cx + (int32_t)lroundf(sx * 12.0f);
        int32_t y1 = cy + (int32_t)lroundf(sy * 12.0f);
        int32_t x2 = cx + (int32_t)lroundf(sx * 15.0f);
        int32_t y2 = cy + (int32_t)lroundf(sy * 15.0f);
        draw_line(fb, x1, y1, x2, y2, COLOR_WHITE);
    }

    char rollbuf[8];
    snprintf(rollbuf, sizeof(rollbuf), "%.0f", (double)effective_deg);
    int32_t roll_y = (panel->priority_mode == PRIORITY_SHUTTER) ? (cy - 13) : (cy + 6);
    draw_text(fb, cx - 10, roll_y, COLOR_WHITE, rollbuf);
}

/* ------------------------------------------------------------------------
 * S2 ("color tech") screen - swatch, compact L*, u*, v*, R, G, B numbers,
 * and a warm<->cool CT gradient strip.
 * ------------------------------------------------------------------------ */

#define CT_GRADIENT_LO 2000.0f
#define CT_GRADIENT_HI 10000.0f

static void disp_panel_draw_colorimeter(disp_panel_t* panel, fb_t* fb)
{
    /* Swatch - what the current reading actually looks like. */
    {
        fb_area_t fill_area = { 1, 1, 38, 30 };
        fb_area_t border_area = { 0, 0, 39, 31 };
        fb_color_t swatch = fb_rgb(
            clamp_u8_int(panel->colorR),
            clamp_u8_int(panel->gVal),
            clamp_u8_int(panel->bVal));
        fb_fill_rect(fb, fill_area, swatch);
        draw_rect_border(fb, border_area, COLOR_WHITE);
    }

    /* Compact L*u*v* / RGB numbers beside the swatch. */
    char buf[16];
    snprintf(buf, sizeof(buf), "L*%3d", panel->lsVal);
    draw_text(fb, 42, 1, COLOR_WHITE, buf);
    snprintf(buf, sizeof(buf), "u*%3d", panel->usVal);
    draw_text(fb, 42, 11, COLOR_WHITE, buf);
    snprintf(buf, sizeof(buf), "v*%3d", panel->vsVal);
    draw_text(fb, 42, 21, COLOR_WHITE, buf);

    snprintf(buf, sizeof(buf), "R%3d", panel->colorR);
    draw_text(fb, 86, 1, COLOR_WHITE, buf);
    snprintf(buf, sizeof(buf), "G%3d", panel->gVal);
    draw_text(fb, 86, 11, COLOR_WHITE, buf);
    snprintf(buf, sizeof(buf), "B%3d", panel->bVal);
    draw_text(fb, 86, 21, COLOR_WHITE, buf);

    /* Warm<->cool gradient strip with a marker at the current CT. */
    for (int x = 0; x < PANEL_W; x++)
    {
        float t = CT_GRADIENT_LO + (CT_GRADIENT_HI - CT_GRADIENT_LO) *
                  ((float)x / (float)(PANEL_W - 1));
        int r, g, b;
        lm_cct_to_rgb(t, &r, &g, &b);
        draw_line(fb, x, 54, x, 63, fb_rgb((uint8_t)r, (uint8_t)g, (uint8_t)b));
    }

    float frac = (panel->ctVal - CT_GRADIENT_LO) / (CT_GRADIENT_HI - CT_GRADIENT_LO);
    if (!(frac > 0.0f)) frac = 0.0f;
    if (frac > 1.0f) frac = 1.0f;
    int32_t marker_x = (int32_t)lroundf(frac * (float)(PANEL_W - 1));
    fb_point_t p0 = { marker_x - 3, 48 };
    fb_point_t p1 = { marker_x + 3, 48 };
    fb_point_t p2 = { marker_x, 53 };
    draw_triangle(fb, p0, p1, p2, COLOR_WHITE);
}

/* ------------------------------------------------------------------------
 * Rendering
 * ------------------------------------------------------------------------ */

static void disp_panel_redraw(disp_panel_t* panel)
{
    char numbuf[16];
    char spd_buf[16];

    fb_t* fb = &panel->fb;
    fb_clear(fb, COLOR_BLACK);

    if (disp_panel_is_shooting_menu(panel->menu_index))
        disp_panel_draw_horizon(panel, fb);
    else if (panel->menu_index == MENU_S2)
        disp_panel_draw_colorimeter(panel, fb);

    for (int i = 0; i < panel->current_menu->button_count; i++)
    {
        const button_t* b = &panel->current_menu->buttons[i];

        bool isActive = false;
        bool isAuto = false;
        if (disp_panel_is_shooting_menu(panel->menu_index))
        {
            if (i == fstop_idx(panel))
            {
                isActive = (panel->priority_mode == PRIORITY_APERTURE);
                isAuto   = (panel->priority_mode == PRIORITY_PROGRAM);
            }
            else if (i == spd_idx(panel))
            {
                isActive = (panel->priority_mode == PRIORITY_SHUTTER);
                isAuto   = (panel->priority_mode == PRIORITY_PROGRAM);
            }
            else if (i == iso_idx(panel))
            {
                isAuto = panel->iso_auto;
            }
        }

        bool selected = (i == panel->selected);
        fb_color_t accent = isActive ? COLOR_YELLOW : (isAuto ? COLOR_GREEN : COLOR_WHITE);
        if (b->selectable && (selected || isActive || isAuto))
        {
            draw_rect_border(fb, b->rect, selected ? COLOR_CYAN : accent);
        }

        fb_color_t text_color = (isActive || isAuto) ? accent : COLOR_WHITE;

        int32_t text_h = FB_FONT_LINE_H;
        int32_t cell_w = b->rect.x2 - b->rect.x1 + 1;
        int32_t cell_h = b->rect.y2 - b->rect.y1 + 1;

        const char* drawValue = NULL;
        if (b->value)
        {
            drawValue = b->value;

            if (panel->menu_index == MENU_S2)
            {
                if (i == 0) { snprintf(numbuf, sizeof(numbuf), "%.0f K", (double)panel->ctVal); drawValue = numbuf; }
            }
            else if (i == iso_idx(panel))
            {
                if (panel->iso_auto)
                {
                    drawValue = "A";
                }
                else
                {
                    float iso_val = lm_parse_stop_token(isoOptions[panel->iso_index]);
                    if (iso_val >= 1000.0f)
                    {
                        float thousands = iso_val / 1000.0f;
                        if (fabsf(thousands - roundf(thousands)) < 0.05f)
                            snprintf(numbuf, sizeof(numbuf), "%.0fk", (double)roundf(thousands));
                        else
                            snprintf(numbuf, sizeof(numbuf), "%.1fk", (double)thousands);
                    }
                    else
                    {
                        snprintf(numbuf, sizeof(numbuf), "%.0f", (double)iso_val);
                    }
                    drawValue = numbuf;
                }
            }
            else if (i == fstop_idx(panel))
            {
                drawValue = fstOptions[panel->fst_index];
            }
            else if (i == spd_idx(panel))
            {
                drawValue = format_spd_display(spdOptions[panel->spd_index], spd_buf, sizeof(spd_buf));
            }
            else if (i == cmp_idx(panel))
            {
                float cmp_val = lm_parse_stop_token(cmpOptions[panel->cmp_index]);
                snprintf(numbuf, sizeof(numbuf), "%+.1f", (double)cmp_val);
                drawValue = numbuf;
            }
            else if (panel->menu_index == MENU_C1)
            {
                if (i == 0) { snprintf(numbuf, sizeof(numbuf), "%.1f", (double)panel->evVal); drawValue = numbuf; }
                else if (i == 1) { snprintf(numbuf, sizeof(numbuf), "%.1f", (double)panel->ctVal); drawValue = numbuf; }
            }
            else if (panel->menu_index == MENU_A1)
            {
                if (i == 0) { snprintf(numbuf, sizeof(numbuf), "%.1f", (double)panel->evVal1); drawValue = numbuf; }
                else if (i == 1) { snprintf(numbuf, sizeof(numbuf), "%.1f", (double)panel->evVal2); drawValue = numbuf; }
                else if (i == 2) { snprintf(numbuf, sizeof(numbuf), "%.1f", (double)panel->evValDelta); drawValue = numbuf; }
            }
            else if (panel->menu_index == MENU_Z1)
            {
                if (i == 0) { snprintf(numbuf, sizeof(numbuf), "%.1f", (double)panel->evVal1); drawValue = numbuf; }
                else if (i == 1) { snprintf(numbuf, sizeof(numbuf), "%.1f", (double)panel->evVal2); drawValue = numbuf; }
                else if (i == 2) { snprintf(numbuf, sizeof(numbuf), "%.0f", (double)panel->ctVal); drawValue = numbuf; }
            }
            else if (panel->menu_index == MENU_F1)
            {
                if (i == 0) { snprintf(numbuf, sizeof(numbuf), "%.1f", (double)panel->meterEv100); drawValue = numbuf; }
                else if (i == 1) { snprintf(numbuf, sizeof(numbuf), "%d:1", panel->rVal); drawValue = numbuf; }
            }
            else if (panel->menu_index == MENU_F2)
            {
                if (i == 0) { snprintf(numbuf, sizeof(numbuf), "%.1f", (double)panel->ftDelta); drawValue = numbuf; }
                else if (i == 1) { snprintf(numbuf, sizeof(numbuf), "%.1f", (double)panel->f1t); drawValue = numbuf; }
                else if (i == 2) { snprintf(numbuf, sizeof(numbuf), "%.1f", (double)panel->f2t); drawValue = numbuf; }
            }
        }

        bool is_ft_delta = (panel->menu_index == MENU_F2 && i == 0);

        int32_t label_w = is_delta_marker(b->text)
            ? (is_ft_delta ? FT_DELTA_GLYPH_W : DELTA_GLYPH_W)
            : text_width(b->text);
        int32_t value_w = drawValue ? text_width(drawValue) : 0;

        bool is_fstop = disp_panel_is_shooting_menu(panel->menu_index) && i == fstop_idx(panel);
        int32_t min_gap = is_fstop ? 0 : 2;
        bool stack = drawValue && (is_delta_marker(b->text) ||
                                    (label_w + value_w + 2 * TEXT_PADDING + min_gap > cell_w));

        if (stack)
        {
            int32_t line_h = text_h - 1;
            int32_t top_ofs = (cell_h - line_h * 2) / 2;
            int32_t top = b->rect.y1 + (top_ofs > 0 ? top_ofs : 0);

            draw_label(fb, b->rect.x1 + TEXT_PADDING, top, text_color, b->text, is_ft_delta);
            draw_text(fb, b->rect.x1 + TEXT_PADDING, top + line_h, text_color, drawValue);
        }
        else
        {
            int32_t y = b->rect.y1 + (cell_h - text_h) / 2;
            int32_t x;

            switch (b->align)
            {
            case TEXT_ALIGN_CENTER:
                x = b->rect.x1 + (cell_w - label_w) / 2;
                break;
            case TEXT_ALIGN_RIGHT:
                x = b->rect.x2 - label_w - TEXT_PADDING + 1;
                break;
            case TEXT_ALIGN_LEFT:
            default:
                x = b->rect.x1 + TEXT_PADDING;
                break;
            }

            draw_label(fb, x, y, text_color, b->text, is_ft_delta);

            if (drawValue)
            {
                int32_t valueX = (b->align == TEXT_ALIGN_LEFT)
                    ? b->rect.x2 - value_w - TEXT_PADDING + 1
                    : b->rect.x1 + TEXT_PADDING;

                draw_text(fb, valueX, y, text_color, drawValue);
            }
        }
    }

    /* Exposure line - drawn once per frame on shooting screens. */
    if (panel->menu_index != MENU_S2)
    {
        draw_line(fb, EXPOSURE_BAR_LEFT, EXPOSURE_BAR_Y, EXPOSURE_BAR_RIGHT, EXPOSURE_BAR_Y, COLOR_WHITE);

        if (panel->arrow_left_overflow)
        {
            if (panel->show_arrow)
            {
                fb_point_t p0 = { EXPOSURE_BAR_LEFT, 52 };
                fb_point_t p1 = { EXPOSURE_BAR_LEFT, 58 };
                fb_point_t p2 = { EXPOSURE_BAR_LEFT + 10, 55 };
                draw_triangle(fb, p0, p1, p2, COLOR_WHITE);
            }
            else
            {
                draw_text(fb, EXPOSURE_BAR_LEFT, 50, COLOR_WHITE, "UDR");
            }
        }
        else if (panel->arrow_right_overflow)
        {
            if (panel->show_arrow)
            {
                fb_point_t p0 = { EXPOSURE_BAR_RIGHT, 52 };
                fb_point_t p1 = { EXPOSURE_BAR_RIGHT, 58 };
                fb_point_t p2 = { EXPOSURE_BAR_RIGHT - 10, 55 };
                draw_triangle(fb, p0, p1, p2, COLOR_WHITE);
            }
            else
            {
                int32_t w = text_width("OVR");
                draw_text(fb, EXPOSURE_BAR_RIGHT - w, 50, COLOR_WHITE, "OVR");
            }
        }
        else
        {
            fb_point_t p0 = { panel->arrow_position - 4, 52 };
            fb_point_t p1 = { panel->arrow_position + 4, 52 };
            fb_point_t p2 = { panel->arrow_position, 58 };
            draw_triangle(fb, p0, p1, p2, COLOR_WHITE);
        }
    }

    /* "P>" marks whichever of f//Spd is locked (Up/Down-editable). */
    if (disp_panel_is_shooting_menu(panel->menu_index) && panel->priority_mode != PRIORITY_PROGRAM)
    {
        int32_t marker_y = (panel->priority_mode == PRIORITY_APERTURE) ? 16 : 32;
        int32_t marker_w = text_width("P>");
        draw_text(fb, 80 - marker_w - 2, marker_y + 3, COLOR_YELLOW, "P>");
    }

    panel->dirty = true;
}
