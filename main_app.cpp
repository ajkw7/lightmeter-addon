/*
 * Desktop simulator for the 128x64 camera light meter UI.
 * Uses a minimal Win32 GDI window that blits the RGB565 framebuffer
 * from disp_panel_framebuffer() and forwards arrow/Enter keys to
 * input_handler_handle_key().
 *
 * The readings are made up (sim_sensor.h), and the panel marks them "SIM".
 *
 * On target MCU hardware, replace this file with your SPI-OLED flush
 * loop and GPIO/keypad polling, and attach an lm_sensor_t that reads the
 * real sensor.
 */

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <stdint.h>
#include <stdlib.h>
#include <time.h>
#include "sim_sensor.h"
#include "top_frame.h"

namespace
{
    const UINT_PTR kBlinkTimerId = 1;
    const UINT     kBlinkTimerMs = 300;
    const wchar_t  kWindowClass[] = L"LightmeterAddonWnd";

    struct AppState
    {
        top_frame_t* frame;
        uint32_t     bgra[FB_WIDTH * FB_HEIGHT];
    };

    void blit_framebuffer(HDC hdc, AppState* state)
    {
        const uint16_t* src = disp_panel_framebuffer(state->frame->panel);
        if (!src) return;

        for (int i = 0; i < FB_WIDTH * FB_HEIGHT; i++)
        {
            uint16_t p = src[i];
            uint32_t r = ((p >> 11) & 0x1Fu);
            uint32_t g = ((p >> 5) & 0x3Fu);
            uint32_t b = (p & 0x1Fu);
            r = (r << 3) | (r >> 2);
            g = (g << 2) | (g >> 4);
            b = (b << 3) | (b >> 2);
            state->bgra[i] = (0xFFu << 24) | (r << 16) | (g << 8) | b;
        }

        BITMAPINFO bmi = {};
        bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        bmi.bmiHeader.biWidth = FB_WIDTH;
        bmi.bmiHeader.biHeight = -FB_HEIGHT; /* top-down */
        bmi.bmiHeader.biPlanes = 1;
        bmi.bmiHeader.biBitCount = 32;
        bmi.bmiHeader.biCompression = BI_RGB;

        StretchDIBits(
            hdc,
            0, 0, FB_WIDTH, FB_HEIGHT,
            0, 0, FB_WIDTH, FB_HEIGHT,
            state->bgra,
            &bmi,
            DIB_RGB_COLORS,
            SRCCOPY);
    }

    lm_key_t map_virtual_key(WPARAM vk)
    {
        switch (vk)
        {
        case VK_LEFT:   return LM_KEY_LEFT;
        case VK_RIGHT:  return LM_KEY_RIGHT;
        case VK_UP:     return LM_KEY_UP;
        case VK_DOWN:   return LM_KEY_DOWN;
        case VK_RETURN: return LM_KEY_ENTER;
        default:        return LM_KEY_NONE;
        }
    }

    LRESULT CALLBACK wnd_proc(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam)
    {
        AppState* state = reinterpret_cast<AppState*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));

        switch (msg)
        {
        case WM_CREATE:
        {
            CREATESTRUCTW* cs = reinterpret_cast<CREATESTRUCTW*>(lparam);
            state = reinterpret_cast<AppState*>(cs->lpCreateParams);
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(state));
            SetTimer(hwnd, kBlinkTimerId, kBlinkTimerMs, NULL);
            return 0;
        }
        case WM_TIMER:
            if (state && state->frame && wparam == kBlinkTimerId)
            {
                disp_panel_blink_tick(state->frame->panel);
                if (disp_panel_is_dirty(state->frame->panel))
                    InvalidateRect(hwnd, NULL, FALSE);
            }
            return 0;

        case WM_KEYDOWN:
            if (state && state->frame)
            {
                lm_key_t key = map_virtual_key(wparam);
                if (key != LM_KEY_NONE)
                {
                    input_handler_handle_key(state->frame->input, key);
                    if (disp_panel_is_dirty(state->frame->panel))
                        InvalidateRect(hwnd, NULL, FALSE);
                }
            }
            return 0;

        case WM_ERASEBKGND:
            return 1;

        case WM_PAINT:
        {
            PAINTSTRUCT ps;
            HDC hdc = BeginPaint(hwnd, &ps);
            if (state && state->frame)
            {
                blit_framebuffer(hdc, state);
                disp_panel_clear_dirty(state->frame->panel);
            }
            EndPaint(hwnd, &ps);
            return 0;
        }
        case WM_DESTROY:
            KillTimer(hwnd, kBlinkTimerId);
            PostQuitMessage(0);
            return 0;

        default:
            return DefWindowProcW(hwnd, msg, wparam, lparam);
        }
    }
}

int main(void)
{
    AppState state = {};
    state.frame = top_frame_create("Lightmeter Add-on");
    if (!state.frame) return -1;

    srand((unsigned)time(NULL)); /* so the readings vary run to run */
    sim_sensor_t sim;
    const lm_sensor_t sensor = sim_sensor_init(&sim);
    disp_panel_set_sensor(state.frame->panel, &sensor);
    disp_panel_read_all(state.frame->panel);
    disp_panel_set_roll_deg(state.frame->panel, 0.0f);

    HINSTANCE hinst = GetModuleHandleW(NULL);

    WNDCLASSEXW wc = {};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = wnd_proc;
    wc.hInstance = hinst;
    wc.hCursor = LoadCursorW(NULL, reinterpret_cast<LPCWSTR>(IDC_ARROW));
    wc.lpszClassName = kWindowClass;

    if (!RegisterClassExW(&wc))
    {
        top_frame_destroy(state.frame);
        return -1;
    }

    const DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
    RECT rc = { 0, 0, FB_WIDTH, FB_HEIGHT };
    AdjustWindowRectEx(&rc, style, FALSE, 0);

    HWND hwnd = CreateWindowExW(
        0,
        kWindowClass,
        L"Lightmeter Add-on",
        style | WS_VISIBLE,
        CW_USEDEFAULT, CW_USEDEFAULT,
        rc.right - rc.left,
        rc.bottom - rc.top,
        NULL, NULL, hinst, &state);

    if (!hwnd)
    {
        top_frame_destroy(state.frame);
        return -1;
    }

    MSG msg;
    while (GetMessageW(&msg, NULL, 0, 0) > 0)
    {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    top_frame_destroy(state.frame);
    return 0;
}
