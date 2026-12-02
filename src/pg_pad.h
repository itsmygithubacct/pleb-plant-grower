/*
 * pg_pad — a gamepad, mapped onto the same pg_input the keyboard fills.
 *
 * The kilix game host delivers keys and the mouse but no gamepad events
 * (see .briefs/SDK-CHANGES.md in the working notes). kitty-input does
 * read pads, from the kernel joystick interface, so the standalone
 * frontend polls them itself (pg_term.c) and passes each event through
 * here. This file is the mapping alone. It is pure and has no device or
 * clock of its own, so it is in the core archive and is unit-tested.
 *
 * The layout follows the common Linux joystick numbering for
 * twin-stick pads:
 *   button 0 (bottom face)  confirm         button 1 (right face)  back
 *   button 2 (left face)    the action list button 3 (top face)    check soil
 *   buttons 4 / 5 (bumpers) page up / down  button 6 (select)      help
 *   button 7 (start)        pause
 *   axes 0 / 1 (left stick) and 6 / 7 (d-pad): move, repeating while held.
 */
#ifndef PG_PAD_H
#define PG_PAD_H

#include "pleb_plant_grower.h"

#include "kitty_input.h"

#include <stdbool.h>
#include <stdint.h>

/* Stick deflection that counts as a press, out of 32767. */
#define PG_PAD_DEADZONE 16000
/* Holding a direction repeats after this delay, then at this interval. */
#define PG_PAD_REPEAT_DELAY_MS 380
#define PG_PAD_REPEAT_EVERY_MS 140

typedef struct pg_pad {
    int8_t dir_x;            /* the held direction, -1, 0 or 1 */
    int8_t dir_y;
    int64_t repeat_at_ms;    /* when a held direction next repeats */
} pg_pad;

void pg_pad_init(pg_pad *pad);

/* Apply one event. `initial` events (a pad's state on connecting) never
 * act, so plugging in a pad with a button held does nothing. */
void pg_pad_event(pg_pad *pad, const kittyin_gamepad_event *event,
                  int64_t now_ms, pg_input *in);

/* Once per frame: repeat a held direction. */
void pg_pad_tick(pg_pad *pad, int64_t now_ms, pg_input *in);

#endif /* PG_PAD_H */
