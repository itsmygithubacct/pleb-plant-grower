/*
 * test_pad — the gamepad mapping, and a pad driving the shell.
 *
 * pg_pad turns kitty-input gamepad events into the pg_input the keyboard
 * fills. Checked here: every button, the stick and d-pad with the dead
 * zone, hold-to-repeat timing, that a pad's resting state on connecting
 * never acts, and that releases do nothing. The "Right confirms" layout
 * (0.2.4) swaps the two face buttons and nothing else. Then a pad alone
 * walks the title menu down to the Greenhouse and opens it, in both
 * layouts.
 */
#include "pg_pad.h"
#include "pg_profile.h"
#include "pg_save.h"
#include "pg_shell.h"
#include "pg_state.h"

#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#define CHECK(condition) do { \
    if (!(condition)) { \
        (void)fprintf(stderr, "%s:%d: CHECK failed: %s\n", \
                      __FILE__, __LINE__, #condition); \
        return false; \
    } \
} while (0)

static pg_input blank(void)
{
    pg_input in;
    memset(&in, 0, sizeof in);
    in.pointer_x = PG_POINTER_NONE;
    in.pointer_y = PG_POINTER_NONE;
    return in;
}

static kittyin_gamepad_event ev(kittyin_gamepad_event_kind kind,
                                uint8_t control, int16_t value, bool initial)
{
    kittyin_gamepad_event event;
    memset(&event, 0, sizeof event);
    event.kind = kind;
    event.control = control;
    event.value = value;
    event.initial = initial;
    return event;
}

static bool test_buttons(void)
{
    pg_pad pad;
    pg_input in;
    kittyin_gamepad_event e;

    pg_pad_init(&pad);
    in = blank();
    e = ev(KITTYIN_GAMEPAD_BUTTON, 0u, 1, false);
    pg_pad_event(&pad, &e, 0, &in);
    CHECK(in.confirm && in.any_key);

    in = blank();
    e = ev(KITTYIN_GAMEPAD_BUTTON, 0u, 0, false);       /* release */
    pg_pad_event(&pad, &e, 0, &in);
    CHECK(!in.confirm && !in.any_key);

    in = blank();
    e = ev(KITTYIN_GAMEPAD_BUTTON, 1u, 1, false);
    pg_pad_event(&pad, &e, 0, &in);
    CHECK(in.cancel);
    in = blank();
    e = ev(KITTYIN_GAMEPAD_BUTTON, 2u, 1, false);
    pg_pad_event(&pad, &e, 0, &in);
    CHECK(in.open_actions);
    in = blank();
    e = ev(KITTYIN_GAMEPAD_BUTTON, 3u, 1, false);
    pg_pad_event(&pad, &e, 0, &in);
    CHECK(in.check_soil);
    in = blank();
    e = ev(KITTYIN_GAMEPAD_BUTTON, 4u, 1, false);
    pg_pad_event(&pad, &e, 0, &in);
    CHECK(in.menu_delta == 3);
    in = blank();
    e = ev(KITTYIN_GAMEPAD_BUTTON, 5u, 1, false);
    pg_pad_event(&pad, &e, 0, &in);
    CHECK(in.menu_delta == -3);
    in = blank();
    e = ev(KITTYIN_GAMEPAD_BUTTON, 6u, 1, false);
    pg_pad_event(&pad, &e, 0, &in);
    CHECK(in.help);
    in = blank();
    e = ev(KITTYIN_GAMEPAD_BUTTON, 7u, 1, false);
    pg_pad_event(&pad, &e, 0, &in);
    CHECK(in.cancel);

    /* A button held while the pad connects reports as initial: nothing. */
    in = blank();
    e = ev(KITTYIN_GAMEPAD_BUTTON, 0u, 1, true);
    pg_pad_event(&pad, &e, 0, &in);
    CHECK(!in.confirm && !in.any_key);
    return true;
}

/* The "Right confirms" layout swaps the two face buttons and nothing
 * else; an out-of-range layout falls back to the standard one. */
static bool test_layout(void)
{
    static const uint8_t OTHERS[] = { 2u, 3u, 4u, 5u, 6u, 7u };
    pg_pad standard;
    pg_pad swapped;
    pg_input a;
    pg_input b;
    kittyin_gamepad_event e;
    size_t index;

    CHECK(strcmp(pg_pad_layout_name(PG_PAD_LAYOUT_STANDARD),
                 "Bottom confirms") == 0);
    CHECK(strcmp(pg_pad_layout_name(PG_PAD_LAYOUT_SWAPPED),
                 "Right confirms") == 0);
    pg_pad_init(&swapped);
    CHECK(swapped.layout == (uint8_t)PG_PAD_LAYOUT_STANDARD);
    swapped.layout = (uint8_t)PG_PAD_LAYOUT_SWAPPED;

    a = blank();
    e = ev(KITTYIN_GAMEPAD_BUTTON, 1u, 1, false);       /* right face */
    pg_pad_event(&swapped, &e, 0, &a);
    CHECK(a.confirm && !a.cancel && a.any_key);
    a = blank();
    e = ev(KITTYIN_GAMEPAD_BUTTON, 0u, 1, false);       /* bottom face */
    pg_pad_event(&swapped, &e, 0, &a);
    CHECK(a.cancel && !a.confirm);
    a = blank();
    e = ev(KITTYIN_GAMEPAD_BUTTON, 1u, 0, false);       /* a release */
    pg_pad_event(&swapped, &e, 0, &a);
    CHECK(!a.confirm && !a.any_key);

    pg_pad_init(&standard);
    for (index = 0u; index < sizeof OTHERS; ++index) {
        a = blank();
        b = blank();
        e = ev(KITTYIN_GAMEPAD_BUTTON, OTHERS[index], 1, false);
        pg_pad_event(&standard, &e, 0, &a);
        pg_pad_event(&swapped, &e, 0, &b);
        CHECK(memcmp(&a, &b, sizeof a) == 0);
    }

    swapped.layout = 9u;
    a = blank();
    e = ev(KITTYIN_GAMEPAD_BUTTON, 0u, 1, false);
    pg_pad_event(&swapped, &e, 0, &a);
    CHECK(a.confirm && swapped.layout == (uint8_t)PG_PAD_LAYOUT_STANDARD);
    return true;
}

static bool test_stick(void)
{
    pg_pad pad;
    pg_input in;
    kittyin_gamepad_event e;

    pg_pad_init(&pad);

    /* Inside the dead zone: nothing. */
    in = blank();
    e = ev(KITTYIN_GAMEPAD_AXIS, 1u, 9000, false);
    pg_pad_event(&pad, &e, 0, &in);
    CHECK(in.move_y == 0);

    /* Pushed down: one move at once. */
    in = blank();
    e = ev(KITTYIN_GAMEPAD_AXIS, 1u, 30000, false);
    pg_pad_event(&pad, &e, 1000, &in);
    CHECK(in.move_y == 1 && in.any_key);

    /* Moving further the same way is not a second press. */
    in = blank();
    e = ev(KITTYIN_GAMEPAD_AXIS, 1u, 32000, false);
    pg_pad_event(&pad, &e, 1010, &in);
    CHECK(in.move_y == 0);

    /* Held: nothing until the delay, then a repeat at each interval. */
    in = blank();
    pg_pad_tick(&pad, 1000 + PG_PAD_REPEAT_DELAY_MS - 1, &in);
    CHECK(in.move_y == 0);
    pg_pad_tick(&pad, 1000 + PG_PAD_REPEAT_DELAY_MS, &in);
    CHECK(in.move_y == 1);
    in = blank();
    pg_pad_tick(&pad, 1000 + PG_PAD_REPEAT_DELAY_MS + 10, &in);
    CHECK(in.move_y == 0);
    pg_pad_tick(&pad, 1000 + PG_PAD_REPEAT_DELAY_MS +
                PG_PAD_REPEAT_EVERY_MS, &in);
    CHECK(in.move_y == 1);

    /* Released: no more repeats. */
    e = ev(KITTYIN_GAMEPAD_AXIS, 1u, 0, false);
    in = blank();
    pg_pad_event(&pad, &e, 3000, &in);
    pg_pad_tick(&pad, 9000, &in);
    CHECK(in.move_y == 0);

    /* The d-pad (axis 6) moves left and right. */
    in = blank();
    e = ev(KITTYIN_GAMEPAD_AXIS, 6u, -32767, false);
    pg_pad_event(&pad, &e, 4000, &in);
    CHECK(in.move_x == -1);

    /* A disconnect drops the held direction. */
    e = ev(KITTYIN_GAMEPAD_DISCONNECTED, 0u, 0, false);
    pg_pad_event(&pad, &e, 4100, &in);
    in = blank();
    pg_pad_tick(&pad, 9000, &in);
    CHECK(in.move_x == 0);

    /* A stick resting off-centre on connect does not move anything, and
     * neither does it count as a fresh push afterwards. */
    pg_pad_init(&pad);
    in = blank();
    e = ev(KITTYIN_GAMEPAD_AXIS, 0u, 32767, true);
    pg_pad_event(&pad, &e, 0, &in);
    CHECK(in.move_x == 0 && !in.any_key);
    e = ev(KITTYIN_GAMEPAD_AXIS, 0u, 32000, false);
    pg_pad_event(&pad, &e, 10, &in);
    CHECK(in.move_x == 0);
    return true;
}

/* The pad alone opens the Greenhouse from the title. */
static pg_state HOME;
static pg_state GREENHOUSE;
static pg_profile PROFILE;
static pg_settings SETTINGS;
static pg_shell SHELL;
static pg_graphics GRAPHICS;    /* zeroed: no art */

static bool test_shell(void)
{
    pg_pad pad;
    pg_input in;
    kittyin_gamepad_event e;
    int64_t now = 0;

    pg_init(&HOME, 7u);
    HOME.anchor.last_wall_s = INT64_C(1813244400);
    pg_init(&GREENHOUSE, 8u);
    pg_profile_defaults(&PROFILE);
    pg_settings_defaults(&SETTINGS);
    memset(&GRAPHICS, 0, sizeof GRAPHICS);
    GRAPHICS.scene = PG_SCENE_NONE;
    pg_shell_init(&SHELL, &HOME, &GREENHOUSE, &SETTINGS, &PROFILE, &GRAPHICS);
    CHECK(SHELL.screen == PG_SHELL_TITLE);
    pg_pad_init(&pad);

    /* Down once on the stick, back to centre, then the bottom face. */
    in = blank();
    e = ev(KITTYIN_GAMEPAD_AXIS, 1u, 32767, false);
    pg_pad_event(&pad, &e, now, &in);
    pg_shell_step(&SHELL, &in, 1.0 / 60.0);
    now += 50;
    in = blank();
    e = ev(KITTYIN_GAMEPAD_AXIS, 1u, 0, false);
    pg_pad_event(&pad, &e, now, &in);
    pg_shell_step(&SHELL, &in, 1.0 / 60.0);
    in = blank();
    e = ev(KITTYIN_GAMEPAD_BUTTON, 0u, 1, false);
    pg_pad_event(&pad, &e, now, &in);
    pg_shell_step(&SHELL, &in, 1.0 / 60.0);
    CHECK(SHELL.screen == PG_SHELL_COMMISSIONS);

    /* And the right face backs out to the title again. */
    in = blank();
    e = ev(KITTYIN_GAMEPAD_BUTTON, 1u, 1, false);
    pg_pad_event(&pad, &e, now, &in);
    pg_shell_step(&SHELL, &in, 1.0 / 60.0);
    CHECK(SHELL.screen == PG_SHELL_TITLE);

    /* With "Right confirms" the same walk uses the other face buttons. */
    PROFILE.pad_layout = (uint8_t)PG_PAD_LAYOUT_SWAPPED;
    pad.layout = PROFILE.pad_layout;
    in = blank();
    e = ev(KITTYIN_GAMEPAD_BUTTON, 1u, 1, false);
    pg_pad_event(&pad, &e, now, &in);
    pg_shell_step(&SHELL, &in, 1.0 / 60.0);
    CHECK(SHELL.screen == PG_SHELL_COMMISSIONS);
    in = blank();
    e = ev(KITTYIN_GAMEPAD_BUTTON, 0u, 1, false);
    pg_pad_event(&pad, &e, now, &in);
    pg_shell_step(&SHELL, &in, 1.0 / 60.0);
    CHECK(SHELL.screen == PG_SHELL_TITLE);
    return true;
}

int main(void)
{
    if (!test_buttons() || !test_layout() || !test_stick() ||
        !test_shell()) {
        (void)fprintf(stderr, "pad: FAILED\n");
        return 1;
    }
    (void)printf("pad: PASS\n");
    return 0;
}
