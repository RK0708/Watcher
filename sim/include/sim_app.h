#pragma once
/* PC simulator: what sim_main.c (the window), sim_platform.c (ESP-IDF and
 * the Watcher's hardware) and each project's sim_app.c say to each other.
 * The same file in all three projects. */
#include <stdbool.h>
#include <stdint.h>
#include <wchar.h>

typedef enum { SIM_IN_CW, SIM_IN_CCW, SIM_IN_CLICK, SIM_IN_LONG, SIM_IN_UP } sim_input_t;

/* The three apps, in the partitions they have on the Watcher. */
enum { SIM_SLOT_HOME, SIM_SLOT_PLAKORO, SIM_SLOT_ADVENTURE, SIM_SLOT_COUNT };

/* sim_app.c, one per project */
extern const wchar_t SIM_APP_TITLE[];
extern const int SIM_CLICK_MIN_MS, SIM_CLICK_MAX_MS; /* a press counts as a click in this range (0 = no limit) */
void sim_app_start(void);              /* what app_main() does after the display is ready */
void sim_app_input(sim_input_t in);    /* a knob event, as main.c's input task hands it on */
void sim_app_stop(void);               /* the window is closing */

/* sim_main.c */
void sim_restart(int slot);            /* close and start that app (esp_restart) */
void sim_quit(void);                   /* close (power off) */

/* sim_platform.c */
void sim_random_seed(uint64_t seed);
bool sim_start_app(int slot, const char *args); /* runs that app's simulator; false if it is not built */
