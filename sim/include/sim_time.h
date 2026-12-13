#pragma once
/* PC simulator, included before watcher-launcher's clock.c: the Watcher's
 * system clock holds local time as if it were UTC (TZ unset), so time()
 * gives the PC's local time the same way. */
#include <sys/time.h>
#include <time.h>
time_t sim_local_time(time_t *t);
int settimeofday(const struct timeval *tv, const void *tz); /* ignored */
#define time(t) sim_local_time(t)
#ifndef gmtime_r
#define gmtime_r(t, r) (gmtime_s((r), (t)) == 0 ? (r) : NULL)
#endif
