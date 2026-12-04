/*
 * pg_pad — see pg_pad.h.
 */
#include "pg_pad.h"

#include <string.h>

void pg_pad_init(pg_pad *pad)
{
    if (pad == NULL) return;
    memset(pad, 0, sizeof *pad);
}

static int8_t direction_of(int16_t value)
{
    if (value <= -PG_PAD_DEADZONE) return -1;
    if (value >= PG_PAD_DEADZONE) return 1;
    return 0;
}

static void press_direction(const pg_pad *pad, pg_input *in)
{
    if (pad->dir_x != 0) in->move_x = pad->dir_x;
    if (pad->dir_y != 0) in->move_y = pad->dir_y;
}

static void axis(pg_pad *pad, uint8_t control, int16_t value,
                 int64_t now_ms, pg_input *in)
{
    int8_t dir = direction_of(value);
    int8_t *held;

    if (control == 0u || control == 6u) {
        held = &pad->dir_x;
    } else if (control == 1u || control == 7u) {
        held = &pad->dir_y;
    } else {
        return;                       /* triggers and the right stick */
    }
    if (dir == *held) return;
    *held = dir;
    if (dir != 0) {
        /* A fresh push acts at once, like a key press. */
        if (held == &pad->dir_x) in->move_x = dir;
        else in->move_y = dir;
        in->any_key = true;
        pad->repeat_at_ms = now_ms + PG_PAD_REPEAT_DELAY_MS;
    }
}

const char *pg_pad_layout_name(uint8_t layout)
{
    return layout == (uint8_t)PG_PAD_LAYOUT_SWAPPED ? "Right confirms"
                                                    : "Bottom confirms";
}

static void button(uint8_t layout, uint8_t control, pg_input *in)
{
    in->any_key = true;
    if (layout == (uint8_t)PG_PAD_LAYOUT_SWAPPED && control <= 1u) {
        control = (uint8_t)(1u - control);
    }
    switch (control) {
    case 0u: in->confirm = true; break;
    case 1u: in->cancel = true; break;
    case 2u: in->open_actions = true; break;
    case 3u: in->check_soil = true; break;
    case 4u: in->menu_delta += 3; break;
    case 5u: in->menu_delta -= 3; break;
    case 6u: in->help = true; break;
    case 7u: in->cancel = true; break;
    default: break;
    }
}

void pg_pad_event(pg_pad *pad, const kittyin_gamepad_event *event,
                  int64_t now_ms, pg_input *in)
{
    if (pad == NULL || event == NULL || in == NULL) return;
    if (pad->layout >= (uint8_t)PG_PAD_LAYOUT_COUNT) {
        pad->layout = (uint8_t)PG_PAD_LAYOUT_STANDARD;
    }
    if (event->kind == KITTYIN_GAMEPAD_DISCONNECTED) {
        pad->dir_x = 0;
        pad->dir_y = 0;
        return;
    }
    if (event->initial) {
        /* Learn where the stick rests without acting on it. */
        if (event->kind == KITTYIN_GAMEPAD_AXIS) {
            if (event->control == 0u || event->control == 6u) {
                pad->dir_x = direction_of(event->value);
            } else if (event->control == 1u || event->control == 7u) {
                pad->dir_y = direction_of(event->value);
            }
        }
        return;
    }
    if (event->kind == KITTYIN_GAMEPAD_AXIS) {
        axis(pad, event->control, event->value, now_ms, in);
    } else if (event->kind == KITTYIN_GAMEPAD_BUTTON && event->value != 0) {
        /* Presses only; releases do nothing. */
        button(pad->layout, event->control, in);
    }
}

void pg_pad_tick(pg_pad *pad, int64_t now_ms, pg_input *in)
{
    if (pad == NULL || in == NULL) return;
    if (pad->dir_x == 0 && pad->dir_y == 0) return;
    if (now_ms < pad->repeat_at_ms) return;
    press_direction(pad, in);
    pad->repeat_at_ms = now_ms + PG_PAD_REPEAT_EVERY_MS;
}
