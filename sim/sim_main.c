/*
 * PC simulator of a Watcher app: the app's own code with LVGL drawing into a
 * Windows window instead of the Watcher's screen. The same file in
 * watcher-launcher, plakoro-hp and watcher-dungeon (keep the copies in
 * step); each project's sim_app.c starts its app and takes the knob.
 *
 *   knob turn     mouse wheel, or the arrow keys (← ↑ = counter-clockwise)
 *   knob press    press the mouse wheel, Enter or Space (hold 2 s = long press)
 *   touch screen  left mouse button (tap, drag to swipe, hold and shake the dice)
 *   F12           save a screenshot (sim/shots/)
 *   Esc           quit
 *
 * Starting another app (esp_restart after esp_ota_set_boot_partition, see
 * sim_platform.c) opens that app's simulator in the same place and closes
 * this one, as the Watcher restarts into it; shutting down closes it. All
 * three share one save file, as they share the nvs partition.
 *
 * --seed N makes the random numbers (dice, who goes first) the same every run.
 * --play "<steps>" runs knob steps by itself, for checking a change without
 * touching anything, e.g.  --play "3000 cw click 1500 shot:menu quit"
 *   <number>  wait that many ms      cw / ccw  turn one detent
 *   click     short press            long      2 s press
 *   tap:x:y   touch the screen at x, y (0..411)
 *   swipe:l / swipe:r / swipe:u / swipe:d   drag across the middle
 *   shot[:name]  screenshot (sim/shots/<name>.bmp)      quit
 * When the steps start another app, the rest of them go on in that app.
 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <mmsystem.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "lvgl.h"

#include "esp_log.h"
#include "esp_timer.h"
#include "sim_app.h"

static const char *TAG = "sim";

#define W 412
#define H 412
#define KNOB_LONG_PRESS_MS 2000 /* as main.c */

static HWND s_wnd;
static uint32_t s_px[W * H];     /* what the Watcher's screen shows, 0xRRGGBB */
static uint32_t s_shown[W * H];  /* with the round mask */
static bool s_mask[W * H];
static bool s_quit;
static int s_restart_slot = -1;  /* the app to start when closing */
static int64_t s_down_us = -1;   /* knob held since */
static bool s_long_fired;
static lv_point_t s_touch;       /* the finger (mouse), in screen pixels */
static bool s_touching;
static int s_view_x0, s_view_y0, s_view_side = W; /* where the screen is drawn */

/* ---- display ---- */

static void flush_cb(lv_disp_drv_t *drv, const lv_area_t *a, lv_color_t *map)
{
    int w = lv_area_get_width(a);
    for (int y = a->y1; y <= a->y2; y++)
        for (int x = a->x1; x <= a->x2; x++)
        {
            uint32_t c = lv_color_to32(map[(y - a->y1) * w + (x - a->x1)]) & 0xFFFFFF;
            s_px[y * W + x] = c;
            s_shown[y * W + x] = s_mask[y * W + x] ? c : 0x202020;
        }
    if (lv_disp_flush_is_last(drv))
        InvalidateRect(s_wnd, NULL, FALSE);
    lv_disp_flush_ready(drv);
}

static void paint(HDC dc)
{
    RECT r;
    GetClientRect(s_wnd, &r);
    int side = r.right < r.bottom ? r.right : r.bottom;
    int x0 = (r.right - side) / 2, y0 = (r.bottom - side) / 2;
    s_view_x0 = x0;
    s_view_y0 = y0;
    s_view_side = side > 0 ? side : W;
    BITMAPINFO bi = { .bmiHeader = { sizeof(BITMAPINFOHEADER), W, -H, 1, 32, BI_RGB } };
    SetStretchBltMode(dc, side % W == 0 ? COLORONCOLOR : HALFTONE);
    StretchDIBits(dc, x0, y0, side, side, 0, 0, W, H, s_shown, &bi, DIB_RGB_COLORS, SRCCOPY);
    HBRUSH bg = CreateSolidBrush(RGB(32, 32, 32));
    RECT bars[4] = { { 0, 0, r.right, y0 }, { 0, y0 + side, r.right, r.bottom },
                     { 0, y0, x0, y0 + side }, { x0 + side, y0, r.right, y0 + side } };
    for (int i = 0; i < 4; i++)
        FillRect(dc, &bars[i], bg);
    DeleteObject(bg);
}

/* F12: sim/shots/shot_<time>.bmp (or <name>.bmp), as the Watcher shows it. */
static void screenshot(const char *name)
{
    char dir[MAX_PATH], fn[MAX_PATH + 80];
    snprintf(dir, sizeof(dir), "%s/sim/shots", SIM_PROJECT_DIR);
    CreateDirectoryA(dir, NULL);
    time_t t = time(NULL);
    char stamp[48];
    strftime(stamp, sizeof(stamp), "shot_%Y%m%d_%H%M%S", localtime(&t));
    snprintf(fn, sizeof(fn), "%s/%s.bmp", dir, name && *name ? name : stamp);
    FILE *f = fopen(fn, "wb");
    if (!f)
        return;
    BITMAPFILEHEADER fh = { 0x4D42, sizeof(fh) + sizeof(BITMAPINFOHEADER) + W * H * 4, 0, 0,
                            sizeof(fh) + sizeof(BITMAPINFOHEADER) };
    BITMAPINFOHEADER ih = { sizeof(ih), W, -H, 1, 32, BI_RGB };
    fwrite(&fh, sizeof(fh), 1, f);
    fwrite(&ih, sizeof(ih), 1, f);
    fwrite(s_shown, 4, W * H, f);
    fclose(f);
    ESP_LOGI(TAG, "screenshot: %s", fn);
}

/* ---- touch screen ---- */

static void touch_read(lv_indev_drv_t *drv, lv_indev_data_t *data)
{
    data->point = s_touch;
    data->state = s_touching ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
}

static void touch_at(LPARAM lp)
{
    int x = ((short)LOWORD(lp) - s_view_x0) * W / s_view_side;
    int y = ((short)HIWORD(lp) - s_view_y0) * H / s_view_side;
    s_touch.x = (lv_coord_t)(x < 0 ? 0 : x >= W ? W - 1 : x);
    s_touch.y = (lv_coord_t)(y < 0 ? 0 : y >= H ? H - 1 : y);
}

/* ---- knob ---- */

static void knob_down(void)
{
    if (s_down_us >= 0)
        return;
    s_down_us = esp_timer_get_time();
    s_long_fired = false;
}

static void knob_up(void)
{
    if (s_down_us < 0)
        return;
    int64_t held = esp_timer_get_time() - s_down_us;
    s_down_us = -1;
    bool click = !s_long_fired && held >= SIM_CLICK_MIN_MS * 1000LL &&
                 (!SIM_CLICK_MAX_MS || held <= SIM_CLICK_MAX_MS * 1000LL);
    if (click)
        sim_app_input(SIM_IN_CLICK);
    else if (!s_long_fired)
        ESP_LOGI(TAG, "knob press of %lld ms ignored", (long long)(held / 1000));
    sim_app_input(SIM_IN_UP);
}

static void knob_poll(void)
{
    if (s_down_us >= 0 && !s_long_fired && esp_timer_get_time() - s_down_us >= KNOB_LONG_PRESS_MS * 1000LL)
    {
        s_long_fired = true;
        sim_app_input(SIM_IN_LONG);
    }
}

static LRESULT CALLBACK wnd_proc(HWND w, UINT m, WPARAM wp, LPARAM lp)
{
    switch (m)
    {
    case WM_PAINT:
    {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(w, &ps);
        paint(dc);
        EndPaint(w, &ps);
        return 0;
    }
    case WM_ERASEBKGND:
        return 1;
    case WM_MOUSEWHEEL:
    {
        static int acc;
        acc += GET_WHEEL_DELTA_WPARAM(wp);
        while (acc <= -WHEEL_DELTA / 2)
        {
            sim_app_input(SIM_IN_CW);
            acc += WHEEL_DELTA;
        }
        while (acc >= WHEEL_DELTA / 2)
        {
            sim_app_input(SIM_IN_CCW);
            acc -= WHEEL_DELTA;
        }
        return 0;
    }
    case WM_LBUTTONDOWN:
        SetCapture(w);
        touch_at(lp);
        s_touching = true;
        return 0;
    case WM_MOUSEMOVE:
        if (s_touching)
            touch_at(lp);
        return 0;
    case WM_LBUTTONUP:
        ReleaseCapture();
        touch_at(lp);
        s_touching = false;
        return 0;
    case WM_MBUTTONDOWN:
        knob_down();
        return 0;
    case WM_MBUTTONUP:
        knob_up();
        return 0;
    case WM_KEYDOWN:
        switch (wp)
        {
        case VK_RIGHT:
        case VK_DOWN:
            sim_app_input(SIM_IN_CW);
            break;
        case VK_LEFT:
        case VK_UP:
            sim_app_input(SIM_IN_CCW);
            break;
        case VK_RETURN:
        case VK_SPACE:
            if (!(lp & (1 << 30))) /* not auto-repeat */
                knob_down();
            break;
        case VK_F12:
            screenshot(NULL);
            break;
        case VK_ESCAPE:
            s_quit = true;
            break;
        }
        return 0;
    case WM_KEYUP:
        if (wp == VK_RETURN || wp == VK_SPACE)
            knob_up();
        return 0;
    case WM_CLOSE:
        s_quit = true;
        return 0;
    }
    return DefWindowProcW(w, m, wp, lp);
}

/* ---- --play: knob steps run by themselves ---- */

static char *s_play;          /* the rest of the steps */
static int64_t s_play_at;     /* when the next step is due (us) */
static int64_t s_release_at = -1;
static int64_t s_swipe_t0 = -1;          /* a swipe being played */
static lv_point_t s_swipe_a, s_swipe_b;

static void play_poll(void)
{
    int64_t now = esp_timer_get_time();
    if (s_swipe_t0 >= 0)
    {
        int64_t t = now - s_swipe_t0;
        if (t >= 250000)
        {
            s_touch = s_swipe_b;
            s_touching = false;
            s_swipe_t0 = -1;
        }
        else
        {
            s_touch.x = (lv_coord_t)(s_swipe_a.x + (s_swipe_b.x - s_swipe_a.x) * t / 250000);
            s_touch.y = (lv_coord_t)(s_swipe_a.y + (s_swipe_b.y - s_swipe_a.y) * t / 250000);
        }
        return;
    }
    if (s_release_at >= 0 && now >= s_release_at)
    {
        s_release_at = -1;
        if (s_touching)
            s_touching = false;
        else
            knob_up();
    }
    while (s_play && *s_play && now >= s_play_at && s_release_at < 0)
    {
        char step[64];
        int n = 0;
        while (*s_play == ' ' || *s_play == ';' || *s_play == ',')
            s_play++;
        while (*s_play && *s_play != ' ' && *s_play != ';' && *s_play != ',' && n < 63)
            step[n++] = *s_play++;
        step[n] = 0;
        if (!n)
            break;
        ESP_LOGI(TAG, "play: %s", step);
        if (step[0] >= '0' && step[0] <= '9')
            s_play_at = now + atoll(step) * 1000;
        else if (!strcmp(step, "cw"))
            sim_app_input(SIM_IN_CW);
        else if (!strcmp(step, "ccw"))
            sim_app_input(SIM_IN_CCW);
        else if (!strcmp(step, "click") || !strcmp(step, "long"))
        {
            knob_down();
            s_release_at = now + (step[0] == 'c' ? 100000 : (KNOB_LONG_PRESS_MS + 200) * 1000LL);
            s_play_at = s_release_at + 1;
        }
        else if (!strncmp(step, "tap:", 4))
        {
            int x = 206, y = 206;
            sscanf(step + 4, "%d:%d", &x, &y);
            s_touch.x = (lv_coord_t)x;
            s_touch.y = (lv_coord_t)y;
            s_touching = true;
            s_release_at = now + 100000;
            s_play_at = s_release_at + 1;
        }
        else if (!strncmp(step, "swipe:", 6))
        {
            int dx = step[6] == 'l' ? -1 : step[6] == 'r' ? 1 : 0;
            int dy = step[6] == 'u' ? -1 : step[6] == 'd' ? 1 : 0;
            s_swipe_a = (lv_point_t){ (lv_coord_t)(206 - dx * 120), (lv_coord_t)(206 - dy * 120) };
            s_swipe_b = (lv_point_t){ (lv_coord_t)(206 + dx * 120), (lv_coord_t)(206 + dy * 120) };
            s_touch = s_swipe_a;
            s_touching = true;
            s_swipe_t0 = now;
            s_play_at = now + 300000;
        }
        else if (!strncmp(step, "shot", 4))
        {
            lv_refr_now(NULL);
            screenshot(step[4] == ':' ? step + 5 : NULL);
        }
        else if (!strcmp(step, "quit"))
            s_quit = true;
        else
            ESP_LOGW(TAG, "play: unknown step %s", step);
    }
}

/* ---- starting another app, closing ---- */

void sim_restart(int slot)
{
    s_restart_slot = slot;
    s_quit = true;
}

void sim_quit(void)
{
    s_quit = true;
}

/* A crash prints where it happened (file:line) before the program ends. */
static LONG WINAPI on_crash(EXCEPTION_POINTERS *ep)
{
    void *frames[24];
    USHORT n = CaptureStackBackTrace(0, 24, frames, NULL);
    uintptr_t base = (uintptr_t)GetModuleHandleW(NULL);
    char exe[MAX_PATH];
    GetModuleFileNameA(NULL, exe, sizeof(exe));
    printf("\n\x1b[31m*** crash: exception 0x%08lx at %p ***\x1b[0m\n",
           (unsigned long)ep->ExceptionRecord->ExceptionCode, ep->ExceptionRecord->ExceptionAddress);
    char cmd[4096];
    int k = snprintf(cmd, sizeof(cmd), "addr2line -f -p -C -e \"%s\" 0x%llx", exe,
                     (unsigned long long)((uintptr_t)ep->ExceptionRecord->ExceptionAddress - base + 0x140000000ULL));
    for (USHORT i = 0; i < n && k < (int)sizeof(cmd) - 32; i++)
        if ((uintptr_t)frames[i] >= base && (uintptr_t)frames[i] < base + 0x10000000)
            k += snprintf(cmd + k, sizeof(cmd) - k, " 0x%llx",
                          (unsigned long long)((uintptr_t)frames[i] - base + 0x140000000ULL));
    fflush(stdout);
    system(cmd);
    fflush(stdout);
    return EXCEPTION_EXECUTE_HANDLER;
}

int main(int argc, char **argv)
{
    SetConsoleOutputCP(CP_UTF8);
    DWORD mode;
    HANDLE out = GetStdHandle(STD_OUTPUT_HANDLE);
    if (GetConsoleMode(out, &mode))
        SetConsoleMode(out, mode | ENABLE_VIRTUAL_TERMINAL_PROCESSING);
    SetUnhandledExceptionFilter(on_crash);
    timeBeginPeriod(1);
    SetProcessDPIAware();
    RECT pos = { 0 };
    for (int i = 1; i + 1 < argc; i++)
        if (!strcmp(argv[i], "--play"))
            s_play = argv[i + 1];
        else if (!strcmp(argv[i], "--seed"))
            sim_random_seed(strtoull(argv[i + 1], NULL, 10));
        else if (!strcmp(argv[i], "--pos")) /* left,top,right,bottom of the previous app's window */
            sscanf(argv[i + 1], "%ld,%ld,%ld,%ld", &pos.left, &pos.top, &pos.right, &pos.bottom);

    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++)
        {
            float dx = x + 0.5f - W / 2.0f, dy = y + 0.5f - H / 2.0f;
            s_mask[y * W + x] = dx * dx + dy * dy <= (W / 2.0f) * (W / 2.0f);
        }

    int scale = GetSystemMetrics(SM_CYSCREEN) > 1000 ? 2 : 1;
    WNDCLASSW wc = { .lpfnWndProc = wnd_proc, .hInstance = GetModuleHandleW(NULL),
                     .hCursor = LoadCursor(NULL, IDC_ARROW), .lpszClassName = L"WatcherSim" };
    RegisterClassW(&wc);
    RECT r = { 0, 0, W * scale, H * scale };
    AdjustWindowRect(&r, WS_OVERLAPPEDWINDOW, FALSE);
    bool have_pos = pos.right > pos.left;
    s_wnd = CreateWindowW(L"WatcherSim", SIM_APP_TITLE, WS_OVERLAPPEDWINDOW,
                          have_pos ? pos.left : CW_USEDEFAULT, have_pos ? pos.top : CW_USEDEFAULT,
                          have_pos ? pos.right - pos.left : r.right - r.left,
                          have_pos ? pos.bottom - pos.top : r.bottom - r.top, NULL, NULL, wc.hInstance, NULL);
    ShowWindow(s_wnd, SW_SHOW);

    lv_init();
    static lv_disp_draw_buf_t draw_buf;
    static lv_color_t buf[W * 40];
    lv_disp_draw_buf_init(&draw_buf, buf, NULL, W * 40);
    static lv_disp_drv_t drv;
    lv_disp_drv_init(&drv);
    drv.hor_res = W;
    drv.ver_res = H;
    drv.flush_cb = flush_cb;
    drv.draw_buf = &draw_buf;
    lv_disp_drv_register(&drv);
    static lv_indev_drv_t touch;
    lv_indev_drv_init(&touch);
    touch.type = LV_INDEV_TYPE_POINTER;
    touch.read_cb = touch_read;
    lv_indev_drv_register(&touch);

    sim_app_start(); /* as app_main() in main.c */
    ESP_LOGI(TAG, "ready: wheel / arrows = turn the knob, wheel press / Enter = press it, "
                  "left button = touch, F12 = screenshot");

    int64_t last = esp_timer_get_time();
    while (!s_quit)
    {
        MSG msg;
        while (PeekMessageW(&msg, NULL, 0, 0, PM_REMOVE))
        {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        knob_poll();
        play_poll();
        int64_t now = esp_timer_get_time();
        lv_tick_inc((uint32_t)((now - last) / 1000));
        last += (now - last) / 1000 * 1000;
        uint32_t wait = lv_timer_handler();
        Sleep(wait < 5 ? wait : 5);
    }
    sim_app_stop();
    if (s_restart_slot >= 0)
    {
        RECT wr;
        GetWindowRect(s_wnd, &wr);
        char args[4096];
        int n = snprintf(args, sizeof(args), "--pos %ld,%ld,%ld,%ld", wr.left, wr.top, wr.right, wr.bottom);
        if (s_play && *s_play) /* the rest of the steps go on in the next app */
            snprintf(args + n, sizeof(args) - n, " --play \"%s\"", s_play);
        sim_start_app(s_restart_slot, args);
    }
    return 0;
}
