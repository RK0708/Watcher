#pragma once

#include <stdbool.h>

#include "lvgl.h"

/*
 * Sends the screen to the PC over the USB serial port (COM6), for
 * watcher-launcher's tools/screen_view.py, which shows it and records it
 * to a video. Identical in watcher-dungeon, plakoro-hp and watcher-launcher:
 * keep the copies in step.
 *
 * The PC sends "SCREEN <baud>" at 115200 baud; the Watcher answers
 * "SCREEN OK <baud>", switches the port to that speed, stops its log output
 * and from then on sends every changed part of the screen as packets:
 *
 *   "\xA5\x5AWS", u8 type (1 = pixels), u8 0, u16 x, u16 y, u16 w, u16 h,
 *   u32 time (ms since start), u32 n, n bytes of run-length coded RGB565
 *   (big-endian, as LVGL draws them), u16 sum of those n bytes
 *
 * Run-length code: control byte c < 0x80: c + 1 pixels follow (2 bytes
 * each); c >= 0x80: the next pixel repeats c - 0x80 + 2 times. Rows run on
 * from one to the next within the rectangle.
 *
 * The PC must send something (a newline) at least every 3 s; otherwise, or
 * on "SCREEN OFF", the Watcher stops, goes back to 115200 baud and logs again.
 * Nothing is sent and nothing is copied while it is off.
 */

/* After bsp_lvgl_init(): wraps the display's flush callback and starts the
 * task that sends. With own_reader, it also reads commands from the serial
 * port itself; otherwise pass each received line to screen_stream_line() and
 * call screen_stream_rx() for every byte received. */
void screen_stream_init(lv_disp_t *disp, bool own_reader);

/* A line received on the serial port; true if it was a SCREEN command. */
bool screen_stream_line(const char *line);

/* Something was received (keeps the stream alive). */
void screen_stream_rx(void);
