#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define FB_WIDTH        128
#define FB_HEIGHT       64
#define FB_FONT_W       8
#define FB_FONT_H       8
#define FB_FONT_LINE_H  9

typedef uint16_t fb_color_t;

typedef struct
{
    int32_t x1;
    int32_t y1;
    int32_t x2;
    int32_t y2;
} fb_area_t;

typedef struct
{
    int32_t x;
    int32_t y;
} fb_point_t;

/* 16 KB RGB565 framebuffer (128x64), ready for SPI-OLED DMA or desktop blit. */
typedef struct
{
    uint16_t pixels[FB_WIDTH * FB_HEIGHT];
} fb_t;

static inline fb_color_t fb_rgb(uint8_t r, uint8_t g, uint8_t b)
{
    return (fb_color_t)((((uint16_t)(r & 0xF8u)) << 8) |
                        (((uint16_t)(g & 0xFCu)) << 3) |
                        ((uint16_t)(b >> 3)));
}

#define FB_COLOR_BLACK   fb_rgb(0, 0, 0)
#define FB_COLOR_WHITE   fb_rgb(255, 255, 255)
#define FB_COLOR_CYAN    fb_rgb(0, 255, 255)
#define FB_COLOR_YELLOW  fb_rgb(255, 255, 0)
#define FB_COLOR_GREEN   fb_rgb(0, 220, 0)

void    fb_clear(fb_t* fb, fb_color_t color);
void    fb_pixel(fb_t* fb, int32_t x, int32_t y, fb_color_t color);
void    fb_fill_rect(fb_t* fb, fb_area_t area, fb_color_t color);
void    fb_draw_rect_border(fb_t* fb, fb_area_t area, fb_color_t color);
void    fb_draw_line(fb_t* fb, int32_t x1, int32_t y1, int32_t x2, int32_t y2, fb_color_t color);
void    fb_draw_triangle(fb_t* fb, fb_point_t p0, fb_point_t p1, fb_point_t p2, fb_color_t color);
int32_t fb_text_width(const char* text);
void    fb_draw_text(fb_t* fb, int32_t x, int32_t y, fb_color_t color, const char* text);

#ifdef __cplusplus
}
#endif
