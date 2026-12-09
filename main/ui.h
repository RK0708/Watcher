#pragma once

/* Knob events, delivered to the UI with the LVGL lock held. */
typedef enum
{
    UI_IN_CW,     /* one detent clockwise */
    UI_IN_CCW,    /* one detent counter-clockwise */
    UI_IN_CLICK,  /* short press */
    UI_IN_LONG,   /* held for 2 s */
    UI_IN_UP,     /* released (after any press, short or long) */
} ui_input_t;

void ui_init(void);
void ui_handle_input(ui_input_t in);

/* Provided by main.c: backlight off, cut system power (restarts if on USB). */
void app_shutdown(void);
/* Provided by main.c: restart into the launcher (home screen). */
void app_go_home(void);
