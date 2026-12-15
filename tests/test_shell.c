/*
 * test_shell — the frame around the plant, driven by real input.
 *
 * Every path a player can take through the menus, pressed out key by key
 * and click by click:
 *
 *   - The title leads everywhere, and Q from the title quits.
 *   - A commission can be started, played to its results, and recorded.
 *     A locked commission refuses to start.
 *   - Esc on the plant pauses. Resume returns to the game, and Give up
 *     returns to the list with nothing scored.
 *   - Settings change with Left/Right and are marked for saving.
 *   - Left alone, the title starts the demo, and any key ends it.
 *   - Nothing a commission or the demo does reaches the home plant.
 *   - Rendering every screen at an odd terminal size never fails.
 */
#include "pg_pad.h"
#include "pg_shell.h"

#include "pg_save.h"
#include "pg_state.h"
#include "pg_ui.h"

#include "kilix_top_down_soft.h"

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define CHECK(condition) do { \
    if (!(condition)) { \
        (void)fprintf(stderr, "%s:%d: CHECK failed: %s\n", \
                      __FILE__, __LINE__, #condition); \
        return false; \
    } \
} while (0)

static pg_state HOME;
static pg_state GREENHOUSE;
static pg_state HOME_BEFORE;
static pg_settings SETTINGS;
static pg_profile PROFILE;
static pg_graphics GRAPHICS;    /* zeroed: no art, every fallback path */
static pg_shell SHELL;

static pg_input none(void)
{
    pg_input in;
    memset(&in, 0, sizeof in);
    in.pointer_x = PG_POINTER_NONE;
    in.pointer_y = PG_POINTER_NONE;
    return in;
}

static void frame(pg_input in)
{
    pg_shell_step(&SHELL, &in, 1.0 / 60.0);
}

static void frames(int count)
{
    int index;
    for (index = 0; index < count; ++index) frame(none());
}

static void press_confirm(void)
{
    pg_input in = none();
    in.confirm = true;
    in.any_key = true;
    frame(in);
}

static void press_cancel(void)
{
    pg_input in = none();
    in.cancel = true;
    in.any_key = true;
    frame(in);
}

static void press_down(int times)
{
    int index;
    for (index = 0; index < times; ++index) {
        pg_input in = none();
        in.move_y = 1;
        in.any_key = true;
        frame(in);
    }
}

static void setup(void)
{
    pg_init(&HOME, 1234u);
    HOME.anchor.last_wall_s = INT64_C(1813244400);
    pg_init(&GREENHOUSE, 5678u);
    pg_settings_defaults(&SETTINGS);
    pg_profile_defaults(&PROFILE);
    memset(&GRAPHICS, 0, sizeof GRAPHICS);
    GRAPHICS.scene = PG_SCENE_NONE;
    pg_shell_init(&SHELL, &HOME, &GREENHOUSE, &SETTINGS, &PROFILE, &GRAPHICS);
    memcpy(&HOME_BEFORE, &HOME, sizeof HOME);
}

static bool test_title_routes(void)
{
    setup();
    CHECK(SHELL.screen == PG_SHELL_TITLE);
    press_cancel();
    CHECK(SHELL.screen == PG_SHELL_TITLE && !SHELL.quit);
    /* Tend your plant. */
    press_confirm();
    CHECK(SHELL.screen == PG_SHELL_HOME);
    /* Esc on the plant pauses; Esc again resumes. */
    press_cancel();
    CHECK(SHELL.screen == PG_SHELL_PAUSE);
    press_cancel();
    CHECK(SHELL.screen == PG_SHELL_HOME);
    /* Pause, then "Back to the title". */
    press_cancel();
    press_down(3);
    press_confirm();
    CHECK(SHELL.screen == PG_SHELL_TITLE);
    /* Records and help close on any key. */
    press_down(2);
    press_confirm();
    CHECK(SHELL.screen == PG_SHELL_RECORDS);
    press_confirm();
    CHECK(SHELL.screen == PG_SHELL_TITLE);
    press_down(2);
    press_confirm();
    CHECK(SHELL.screen == PG_SHELL_HELP);
    press_cancel();
    CHECK(SHELL.screen == PG_SHELL_TITLE);
    /* Quit, the last item, one below How to play. */
    CHECK(SHELL.title_menu.selected == 4u);
    press_down(1);
    press_confirm();
    CHECK(SHELL.quit);
    /* And Q from the title quits too. */
    setup();
    {
        pg_input in = none();
        in.quit = true;
        frame(in);
    }
    CHECK(SHELL.quit);
    setup();
    pg_shell_open_home(&SHELL);
    SHELL.played_seconds = 3.5f;
    uint32_t before = PROFILE.seconds_played;
    pg_shell_request_quit(&SHELL);
    pg_shell_request_quit(&SHELL);
    CHECK(SHELL.quit && SHELL.profile_dirty);
    CHECK(PROFILE.seconds_played == before + 3u);
    return true;
}

static bool test_settings(void)
{
    uint16_t music;
    pg_input right = none();
    right.move_x = 1;
    right.any_key = true;

    setup();
    press_down(3);
    press_confirm();
    CHECK(SHELL.screen == PG_SHELL_SETTINGS);
    /* Row 1 is the music volume: one step down. */
    press_down(1);
    music = SETTINGS.music_gain_l;
    {
        pg_input left = none();
        left.move_x = -1;
        frame(left);
    }
    CHECK(SETTINGS.music_gain_l < music);
    CHECK(SHELL.settings_dirty && SHELL.profile_dirty);
    /* Row 5 toggles reduce motion, which reaches both plants. */
    press_down(4);
    frame(right);
    CHECK(PROFILE.reduce_motion);
    frame(none());
    CHECK(HOME.fx.reduce_motion && GREENHOUSE.fx.reduce_motion);
    /* Row 3, the room: walk the whole cycle and land back on Auto. With
     * no scenes loaded that is Auto, Plain, Auto. */
    {
        int index;
        for (index = 0; index < 2; ++index) {
            pg_input up = none();
            up.move_y = -1;
            frame(up);
        }
    }
    CHECK(SHELL.settings_menu.selected == 3u);
    frame(right);
    CHECK(!SETTINGS.backdrops_enabled);
    CHECK(pg_shell_backdrop(&SHELL) == NULL);
    frame(right);
    CHECK(SETTINGS.backdrops_enabled && PROFILE.backdrop_auto);
    /* Row 7, Pad buttons: right swaps the layout, right again restores. */
    press_down(4);
    CHECK(SHELL.settings_menu.selected == 7u);
    CHECK(PROFILE.pad_layout == (uint8_t)PG_PAD_LAYOUT_STANDARD);
    frame(right);
    CHECK(PROFILE.pad_layout == (uint8_t)PG_PAD_LAYOUT_SWAPPED);
    frame(right);
    CHECK(PROFILE.pad_layout == (uint8_t)PG_PAD_LAYOUT_STANDARD);
    press_cancel();
    CHECK(SHELL.screen == PG_SHELL_TITLE);
    return true;
}

static bool test_commission_to_results(void)
{
    int guard;

    setup();
    PROFILE.speed = (uint8_t)PG_SPEED_HURRIED;
    press_down(1);
    press_confirm();
    CHECK(SHELL.screen == PG_SHELL_COMMISSIONS);
    /* The third is locked until the second has a star. */
    press_down(2);
    press_confirm();
    CHECK(SHELL.screen == PG_SHELL_COMMISSIONS);
    /* The first is open. */
    {
        int index;
        for (index = 0; index < 2; ++index) {
            pg_input up = none();
            up.move_y = -1;
            frame(up);
        }
    }
    press_confirm();
    CHECK(SHELL.screen == PG_SHELL_GREENHOUSE);
    CHECK(SHELL.intro > 0.0f);
    /* The clock is held under the goal banner. */
    frames(30);
    CHECK(SHELL.run.virtual_s == 0.0);
    press_confirm();
    CHECK(SHELL.intro == 0.0f);
    /* Time stands still while the action list is open. */
    {
        pg_input tab = none();
        double before;
        tab.open_actions = true;
        frame(tab);
        CHECK(GREENHOUSE.ui.verbs_open);
        before = SHELL.run.virtual_s;
        frames(30);
        CHECK(SHELL.run.virtual_s == before);
        press_cancel();
        CHECK(!GREENHOUSE.ui.verbs_open);
        CHECK(SHELL.screen == PG_SHELL_GREENHOUSE);
    }
    /* Play it out, watering whenever the soil is dry. */
    for (guard = 0; guard < 60 * 60 * 5 &&
                    SHELL.screen == PG_SHELL_GREENHOUSE; ++guard) {
        pg_input in = none();
        if ((guard % 60) == 0 &&
            GREENHOUSE.plants[0].moisture_top < 3000u) {
            in.water = true;
        }
        frame(in);
    }
    CHECK(SHELL.screen == PG_SHELL_RESULTS);
    CHECK(PROFILE.commissions_played == 1u);
    CHECK(PROFILE.best_score[0] == SHELL.run.score);
    CHECK(PROFILE.waterings > 0u);
    /* Results wait for the stars, then Enter goes back to the list. */
    press_confirm();
    CHECK(SHELL.screen == PG_SHELL_RESULTS);
    frames(60);
    press_confirm();
    CHECK(SHELL.screen == PG_SHELL_COMMISSIONS);
    /* None of that touched the home plant. */
    CHECK(memcmp(&HOME.plants[0], &HOME_BEFORE.plants[0],
                 sizeof HOME.plants[0]) == 0);
    CHECK(HOME.clock.care_seconds_total == HOME_BEFORE.clock.care_seconds_total);
    return true;
}

static bool test_give_up(void)
{
    setup();
    press_down(1);
    press_confirm();
    press_confirm();               /* the first commission */
    press_confirm();               /* past the banner */
    frames(60);
    press_cancel();
    CHECK(SHELL.screen == PG_SHELL_PAUSE);
    press_down(4);                 /* Give up */
    press_confirm();
    CHECK(SHELL.screen == PG_SHELL_COMMISSIONS);
    CHECK(SHELL.run.end == (uint8_t)PG_RUN_ABANDONED);
    CHECK(PROFILE.best_score[0] == 0u && PROFILE.best_stars[0] == 0u);
    CHECK(PROFILE.commissions_played == 1u);
    return true;
}

static bool test_demo(void)
{
    int guard;
    setup();
    frames((int)(PG_SHELL_ATTRACT_SECONDS * 60.0f) + 2);
    CHECK(SHELL.screen == PG_SHELL_DEMO);
    frames(60 * 5);
    CHECK(SHELL.screen == PG_SHELL_DEMO);
    /* The autopilot has been doing things, and none of them count. */
    CHECK(GREENHOUSE.fx.note_count > 0u);
    CHECK(PROFILE.actions == 0u);
    {
        pg_input key = none();
        key.any_key = true;
        frame(key);
    }
    CHECK(SHELL.screen == PG_SHELL_TITLE);
    /* Left to itself, the demo hands back to the title. */
    frames((int)(PG_SHELL_ATTRACT_SECONDS * 60.0f) + 2);
    CHECK(SHELL.screen == PG_SHELL_DEMO);
    for (guard = 0; guard < (int)(PG_SHELL_DEMO_SECONDS * 60.0f) + 10 &&
                    SHELL.screen == PG_SHELL_DEMO; ++guard) {
        frame(none());
    }
    CHECK(SHELL.screen == PG_SHELL_TITLE);
    CHECK(memcmp(&HOME.plants[0], &HOME_BEFORE.plants[0],
                 sizeof HOME.plants[0]) == 0);
    return true;
}

static bool test_render_every_screen(void)
{
    static ki_td_soft_renderer renderer;
    pg_render_result result;
    uint8_t screen;

    setup();
    CHECK(ki_td_soft_renderer_init(&renderer, 733, 411));
    for (screen = 0u; screen < (uint8_t)PG_SHELL_SCREEN_COUNT; ++screen) {
        SHELL.screen = screen;
        SHELL.back = (uint8_t)PG_SHELL_TITLE;
        if (!pg_shell_render(&SHELL, &renderer, &result)) {
            ki_td_soft_renderer_destroy(&renderer);
            CHECK(false);
        }
        if (!result.full_frame) {
            ki_td_soft_renderer_destroy(&renderer);
            CHECK(false);
        }
    }
    ki_td_soft_renderer_destroy(&renderer);
    return true;
}

static bool test_mouse(void)
{
    pg_input click = none();

    setup();
    /* Clicking the second title row opens the Greenhouse. */
    click.pointer_x = 300;
    click.pointer_y = 78 + 14 + 5;
    click.pointer_moved = true;
    click.pointer_pressed = true;
    frame(click);
    CHECK(SHELL.screen == PG_SHELL_COMMISSIONS);
    /* Clicking the first commission starts it. */
    click.pointer_x = 40;
    click.pointer_y = 44 + 5;
    frame(click);
    CHECK(SHELL.screen == PG_SHELL_GREENHOUSE);
    /* A click on a toolbar button applies its verb. */
    frame(click);                       /* dismiss the banner */
    {
        uint32_t before;
        int slot_x = pg_ui_toolbar_hit(8 + 2 * 23 + 5, 242 + 5) == 2
                   ? 8 + 2 * 23 + 5 : -1;
        CHECK(slot_x > 0);
        click.pointer_x = slot_x;
        click.pointer_y = 242 + 5;
        before = PROFILE.actions;
        frame(click);
        frame(none());
        CHECK(PROFILE.actions == before + 1u);
    }
    return true;
}

int main(void)
{
    int failures = 0;

    if (!test_title_routes()) failures += 1;
    if (!test_settings()) failures += 1;
    if (!test_commission_to_results()) failures += 1;
    if (!test_give_up()) failures += 1;
    if (!test_demo()) failures += 1;
    if (!test_render_every_screen()) failures += 1;
    if (!test_mouse()) failures += 1;
    if (failures != 0) {
        (void)fprintf(stderr, "shell: %d FAILED\n", failures);
        return 1;
    }
    (void)printf("shell: PASS\n");
    return 0;
}
