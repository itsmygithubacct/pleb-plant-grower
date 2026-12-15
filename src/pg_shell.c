/*
 * pg_shell — see pg_shell.h.
 *
 * Every player-visible string in this file is scanned against the myth
 * blocklist by tests/test_content.py.
 */
#include "pg_shell.h"

#include "pg_actions.h"
#include "pg_audio.h"
#include "pg_content.h"
#include "pg_feedback.h"
#include "pg_pad.h"
#include "pg_plant.h"
#include "pg_render.h"
#include "pg_scene.h"
#include "pg_theme.h"
#include "pg_ui.h"

#include "kilix_top_down_soft.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

/* ---- menus ----------------------------------------------------------------
 *
 * Every menu in the shell is a column of rows: arrows or the wheel move,
 * Enter or a click chooses, the pointer hovering a row focuses it. One
 * geometry struct serves drawing and hit-testing so they cannot disagree. */
typedef struct pg_menu_box {
    float x, y, w, row;
} pg_menu_box;

static int menu_hit(const pg_menu_box *box, size_t count, int px, int py)
{
    int row;
    if (px == PG_POINTER_NONE || py == PG_POINTER_NONE) return -1;
    if ((float)px < box->x || (float)px >= box->x + box->w) return -1;
    if ((float)py < box->y) return -1;
    row = (int)(((float)py - box->y) / box->row);
    if (row < 0 || (size_t)row >= count) return -1;
    return row;
}

/* Up/down/wheel/hover. Returns true when the selection moved. */
static bool menu_navigate(kilix_ui_focus *focus, const pg_menu_box *box,
                          const pg_input *in, int8_t *hover)
{
    int hit;
    if (in->move_y != 0 || in->menu_delta != 0) {
        int delta = in->move_y != 0 ? in->move_y : -in->menu_delta;
        (void)kilix_ui_focus_apply(focus, delta < 0 ? KILIX_UI_ACTION_UP
                                                    : KILIX_UI_ACTION_DOWN,
                                   NULL);
        return true;
    }
    hit = menu_hit(box, focus->item_count, in->pointer_x, in->pointer_y);
    if (hover != NULL) *hover = (int8_t)hit;
    if (hit >= 0 && (in->pointer_moved || in->pointer_pressed) &&
        (size_t)hit != focus->selected) {
        focus->selected = (size_t)hit;
        return true;
    }
    return false;
}

/* Enter, Space, or a click on a row. */
static bool menu_chosen(const pg_menu_box *box, const kilix_ui_focus *focus,
                        const pg_input *in)
{
    if (in->confirm) return true;
    return in->pointer_pressed &&
           menu_hit(box, focus->item_count, in->pointer_x, in->pointer_y) >= 0;
}

static void draw_menu(ki_td_soft_renderer *renderer, const ki_td_view *view,
                      const pg_menu_box *box, const char *const *labels,
                      size_t count, size_t selected, float time)
{
    size_t index;
    for (index = 0u; index < count; ++index) {
        float y = box->y + (float)index * box->row;
        bool on = index == selected;
        if (on) {
            float pulse = 0.75f + 0.15f * sinf(time * 4.0f);
            pg_well(renderer, view, box->x, y, box->w, box->row - 2.0f,
                    PG_ACCENT_DEEP, pulse);
            pg_text(renderer, view, box->x + 5.0f,
                    y + (box->row - 2.0f) * 0.5f - 4.0f, ">", PG_GOLD,
                    PG_TEXT_SMALL, PG_ALIGN_LEFT);
        }
        pg_text(renderer, view, box->x + 13.0f,
                y + (box->row - 2.0f) * 0.5f - 4.0f, labels[index],
                on ? PG_INK : PG_INK_MUTED, PG_TEXT_SMALL, PG_ALIGN_LEFT);
    }
}

/* ---- layout --------------------------------------------------------------- */

static const char *const TITLE_ITEMS[] = {
    "Tend your plant", "Greenhouse", "Records", "Settings", "How to play",
    "Quit"
};
#define PG_TITLE_ITEM_COUNT 6u
static const pg_menu_box TITLE_BOX = { 284.0f, 78.0f, 128.0f, 14.0f };

static const char *const PAUSE_HOME[] = {
    "Resume", "How to play", "Settings", "Back to the title", "Quit"
};
static const char *const PAUSE_GREENHOUSE[] = {
    "Resume", "How to play", "Settings", "Start again", "Give up",
    "Quit"
};
static const pg_menu_box PAUSE_BOX = { 180.0f, 92.0f, 120.0f, 14.0f };

#define PG_SETTINGS_ROWS 9u
static const pg_menu_box SETTINGS_BOX = { 110.0f, 58.0f, 260.0f, 16.0f };

static const pg_menu_box COMMISSION_BOX = { 16.0f, 44.0f, 176.0f, 18.0f };

static const pg_menu_box RESULTS_BOX = { 176.0f, 204.0f, 128.0f, 14.0f };
static const char *const RESULTS_ITEMS[] = { "Back to the list", "Try again" };

/* ---- screen changes ------------------------------------------------------ */

static void fold_play_time(pg_shell *shell)
{
    if (shell->profile != NULL && shell->played_seconds >= 1.0f) {
        uint32_t whole = (uint32_t)shell->played_seconds;
        shell->profile->seconds_played += whole;
        shell->played_seconds -= (float)whole;
        shell->profile_dirty = true;
    }
}

void pg_shell_request_quit(pg_shell *shell)
{
    if (shell == NULL) return;
    fold_play_time(shell);
    shell->quit = true;
}

static void go(pg_shell *shell, uint8_t screen)
{
    if (screen >= (uint8_t)PG_SHELL_SCREEN_COUNT) return;
    fold_play_time(shell);
    shell->screen = screen;
    shell->screen_time = 0.0f;
    shell->fade = 1.0f;
    shell->idle = 0.0f;
    shell->hover = -1;
}

void pg_shell_init(pg_shell *shell, pg_state *home, pg_state *greenhouse,
                   pg_settings *settings, pg_profile *profile,
                   pg_graphics *graphics)
{
    if (shell == NULL) return;
    memset(shell, 0, sizeof *shell);
    shell->home = home;
    shell->greenhouse = greenhouse;
    shell->settings = settings;
    shell->profile = profile;
    shell->graphics = graphics;
    shell->screen = (uint8_t)PG_SHELL_TITLE;
    shell->back = (uint8_t)PG_SHELL_TITLE;
    shell->playing = (uint8_t)PG_SHELL_HOME;
    shell->fade = 1.0f;
    shell->hover = -1;
    kilix_ui_focus_init(&shell->title_menu, PG_TITLE_ITEM_COUNT,
                        PG_TITLE_ITEM_COUNT);
    kilix_ui_focus_init(&shell->pause_menu, 5u, 6u);
    kilix_ui_focus_init(&shell->settings_menu, PG_SETTINGS_ROWS,
                        PG_SETTINGS_ROWS);
    kilix_ui_focus_init(&shell->commissions, PG_COMMISSION_COUNT,
                        PG_COMMISSION_COUNT);
    pg_autopilot_init(&shell->pilot);
}

void pg_shell_open_home(pg_shell *shell)
{
    if (shell == NULL) return;
    shell->playing = (uint8_t)PG_SHELL_HOME;
    go(shell, (uint8_t)PG_SHELL_HOME);
    shell->fade = 0.0f;
}

static void open_pause(pg_shell *shell)
{
    shell->playing = shell->screen;
    kilix_ui_focus_init(&shell->pause_menu,
                        shell->playing == (uint8_t)PG_SHELL_GREENHOUSE ? 6u
                                                                       : 5u,
                        6u);
    go(shell, (uint8_t)PG_SHELL_PAUSE);
    shell->fade = 0.0f;
}

static void start_commission(pg_shell *shell, uint8_t index)
{
    uint64_t seed = (uint64_t)index * UINT64_C(7919) +
                    (shell->profile != NULL ? shell->profile->commissions_played
                                            : 0u);
    pg_run_start(&shell->run, shell->greenhouse, index,
                 shell->profile != NULL ? shell->profile->speed
                                        : (uint8_t)PG_SPEED_BRISK,
                 seed);
    shell->intro = 3.0f;
    shell->new_best = false;
    shell->playing = (uint8_t)PG_SHELL_GREENHOUSE;
    go(shell, (uint8_t)PG_SHELL_GREENHOUSE);
}

static void start_demo(pg_shell *shell)
{
    pg_run_start(&shell->run, shell->greenhouse, shell->demo_commission,
                 (uint8_t)PG_SPEED_HURRIED,
                 UINT64_C(0xde70) + shell->demo_commission);
    shell->demo_commission =
        (uint8_t)((shell->demo_commission + 1u) % PG_COMMISSION_COUNT);
    pg_autopilot_init(&shell->pilot);
    shell->pilot_timer = 0.0f;
    shell->demo_time = 0.0f;
    go(shell, (uint8_t)PG_SHELL_DEMO);
}

/* ---- per-frame bookkeeping ---------------------------------------------- */

static void fold_tallies(pg_shell *shell, pg_state *state)
{
    pg_profile *p = shell->profile;
    pg_fx *fx;
    if (state == NULL) return;
    fx = &state->fx;
    if (p != NULL && (fx->tally_actions | fx->tally_waterings |
                      fx->tally_feeds | fx->tally_leaves) != 0u) {
        p->actions += fx->tally_actions;
        p->waterings += fx->tally_waterings;
        p->feeds += fx->tally_feeds;
        p->leaves_seen += fx->tally_leaves;
        shell->profile_dirty = true;
    }
    fx->tally_actions = 0u;
    fx->tally_waterings = 0u;
    fx->tally_feeds = 0u;
    fx->tally_leaves = 0u;
}

static bool plant_modal_open(const pg_state *state)
{
    return state->ui.verbs_open || state->ui.picker_open ||
           state->ui.help_open;
}

/* Esc or Q on a plant's own home screen, with nothing open over it, is the
 * shell's: it pauses. Anywhere else, the plant UI uses Esc to step back. */
static bool wants_pause(const pg_state *state, const pg_input *in)
{
    if (!(in->cancel || in->quit)) return false;
    return state->ui.screen == (uint8_t)PG_SCREEN_PLANT &&
           !plant_modal_open(state);
}

/* ---- settings ------------------------------------------------------------- */

static int backdrop_choice(const pg_shell *shell)
{
    /* 0 = Auto, 1..N = a scene, N+1 = Off */
    size_t scenes = pg_graphics_scene_count(shell->graphics);
    if (!shell->settings->backdrops_enabled) return (int)scenes + 1;
    if (shell->profile->backdrop_auto) return 0;
    return 1 + (int)shell->settings->backdrop_scene_id;
}

static void set_backdrop_choice(pg_shell *shell, int choice)
{
    int scenes = (int)pg_graphics_scene_count(shell->graphics);
    int total = scenes + 2;
    choice = ((choice % total) + total) % total;
    if (choice == scenes + 1) {
        shell->settings->backdrops_enabled = false;
    } else {
        shell->settings->backdrops_enabled = true;
        shell->profile->backdrop_auto = choice == 0;
        if (choice > 0) {
            shell->settings->backdrop_scene_id = (uint8_t)(choice - 1);
        }
    }
}

static void adjust_gain(uint16_t *gain, int delta)
{
    int steps = (int)(((uint32_t)*gain * 10u + PG_LEVEL_MAX / 2u) /
                      PG_LEVEL_MAX);
    steps += delta;
    if (steps < 0) steps = 0;
    if (steps > 10) steps = 10;
    *gain = (uint16_t)((uint32_t)steps * PG_LEVEL_MAX / 10u);
}

static void settings_change(pg_shell *shell, size_t row, int delta)
{
    if (shell->settings == NULL || shell->profile == NULL) return;
    switch (row) {
    case 0: adjust_gain(&shell->settings->master_gain_l, delta); break;
    case 1: adjust_gain(&shell->settings->music_gain_l, delta); break;
    case 2: adjust_gain(&shell->settings->sfx_gain_l, delta); break;
    case 3: set_backdrop_choice(shell, backdrop_choice(shell) + delta); break;
    case 4:
        shell->settings->faces_enabled = !shell->settings->faces_enabled;
        break;
    case 5:
        shell->profile->reduce_motion = !shell->profile->reduce_motion;
        break;
    case 6: {
        int speed = (int)shell->profile->speed + delta;
        speed = ((speed % (int)PG_SPEED_COUNT) + (int)PG_SPEED_COUNT) %
                (int)PG_SPEED_COUNT;
        shell->profile->speed = (uint8_t)speed;
        break;
    }
    case 7: {
        int layout = (int)shell->profile->pad_layout + delta;
        layout = ((layout % (int)PG_PAD_LAYOUT_COUNT) +
                  (int)PG_PAD_LAYOUT_COUNT) % (int)PG_PAD_LAYOUT_COUNT;
        shell->profile->pad_layout = (uint8_t)layout;
        break;
    }
    default:
        return;
    }
    shell->settings_dirty = true;
    shell->profile_dirty = true;
}

/* ---- step ----------------------------------------------------------------- */

static void step_title(pg_shell *shell, const pg_input *in)
{
    if (menu_navigate(&shell->title_menu, &TITLE_BOX, in, &shell->hover)) {
        pg_audio_push(shell->home, (uint8_t)PG_AUDIO_UI_MOVE, 0.5f, 1.0f);
    }
    if (in->quit) {
        pg_shell_request_quit(shell);
        return;
    }
    if (!menu_chosen(&TITLE_BOX, &shell->title_menu, in)) {
        if (shell->idle >= PG_SHELL_ATTRACT_SECONDS) start_demo(shell);
        return;
    }
    pg_audio_push(shell->home, (uint8_t)PG_AUDIO_UI_ACCEPT, 0.7f, 1.0f);
    switch (shell->title_menu.selected) {
    case 0: shell->playing = (uint8_t)PG_SHELL_HOME;
            go(shell, (uint8_t)PG_SHELL_HOME); break;
    case 1: go(shell, (uint8_t)PG_SHELL_COMMISSIONS); break;
    case 2: shell->back = (uint8_t)PG_SHELL_TITLE;
            go(shell, (uint8_t)PG_SHELL_RECORDS); break;
    case 3: shell->back = (uint8_t)PG_SHELL_TITLE;
            go(shell, (uint8_t)PG_SHELL_SETTINGS); break;
    case 4: shell->back = (uint8_t)PG_SHELL_TITLE;
            go(shell, (uint8_t)PG_SHELL_HELP); break;
    default: pg_shell_request_quit(shell); break;
    }
}

static void step_commissions(pg_shell *shell, const pg_input *in)
{
    size_t selected;
    if (in->cancel || in->quit) {
        go(shell, (uint8_t)PG_SHELL_TITLE);
        return;
    }
    if (menu_navigate(&shell->commissions, &COMMISSION_BOX, in,
                      &shell->hover)) {
        pg_audio_push(shell->home, (uint8_t)PG_AUDIO_UI_MOVE, 0.5f, 1.0f);
    }
    if (in->move_x != 0 && shell->profile != NULL) {
        int speed = (int)shell->profile->speed + in->move_x;
        if (speed < 0) speed = 0;
        if (speed >= (int)PG_SPEED_COUNT) speed = (int)PG_SPEED_COUNT - 1;
        shell->profile->speed = (uint8_t)speed;
        shell->profile_dirty = true;
        pg_audio_push(shell->home, (uint8_t)PG_AUDIO_UI_MOVE, 0.5f, 1.2f);
    }
    if (!menu_chosen(&COMMISSION_BOX, &shell->commissions, in)) return;
    selected = shell->commissions.selected;
    if (!pg_profile_commission_open(shell->profile, selected)) {
        pg_audio_push(shell->home, (uint8_t)PG_AUDIO_UI_REJECT, 0.8f, 1.0f);
        return;
    }
    pg_audio_push(shell->home, (uint8_t)PG_AUDIO_UI_ACCEPT, 0.8f, 1.0f);
    start_commission(shell, (uint8_t)selected);
}

static void step_home(pg_shell *shell, const pg_input *in, double seconds)
{
    pg_state *home = shell->home;
    int64_t planted = home->plant_count > 0u
                    ? home->plants[0].planted_wall_s : 0;
    uint8_t screen = home->ui.screen;

    shell->played_seconds += (float)seconds;
    if (wants_pause(home, in)) {
        open_pause(shell);
        return;
    }
    pg_update(home, in, seconds);
    if (home->plant_count > 0u && home->plants[0].planted_wall_s != planted &&
        screen == (uint8_t)PG_SCREEN_CHOOSER) {
        shell->profile->plants_started += 1u;
        shell->profile_dirty = true;
        shell->home_dirty = true;
    }
    if (home->fx.tally_actions != 0u) shell->home_dirty = true;
    fold_tallies(shell, home);
}

static void step_greenhouse(pg_shell *shell, const pg_input *in,
                            double seconds)
{
    pg_state *gh = shell->greenhouse;
    uint32_t actions_before;

    shell->played_seconds += (float)seconds;
    if (shell->intro > 0.0f) {
        /* The goal banner: the clock is held until it is read. */
        shell->intro -= (float)seconds;
        if (in->confirm || in->pointer_pressed || in->cancel) {
            shell->intro = 0.0f;
        }
        pg_update(gh, &(pg_input){ .pointer_x = PG_POINTER_NONE,
                                   .pointer_y = PG_POINTER_NONE },
                  seconds);
        return;
    }
    if (wants_pause(gh, in)) {
        open_pause(shell);
        return;
    }
    actions_before = gh->fx.tally_actions;
    pg_update(gh, in, seconds);
    if (gh->fx.tally_actions != actions_before) {
        pg_run_note_action(&shell->run, false);
    }
    fold_tallies(shell, gh);
    /* Time stands still while a list or the help card is open: choosing is
     * not the part of the game that should be timed. */
    if (!plant_modal_open(gh) &&
        gh->ui.screen == (uint8_t)PG_SCREEN_PLANT) {
        if (pg_run_step(&shell->run, gh, seconds)) {
            shell->new_best = pg_profile_record_run(shell->profile,
                                                    &shell->run);
            shell->profile_dirty = true;
            pg_audio_push(gh, shell->run.stars > 0u
                                  ? (uint8_t)PG_AUDIO_GROWTH
                                  : (uint8_t)PG_AUDIO_WILT,
                          1.0f, 1.0f);
            kilix_ui_focus_init(&shell->pause_menu, 2u, 2u);
            go(shell, (uint8_t)PG_SHELL_RESULTS);
            shell->fade = 0.0f;
        }
    }
}

static void step_demo(pg_shell *shell, const pg_input *in, double seconds)
{
    pg_state *gh = shell->greenhouse;
    pg_input none;

    if (in->any_key || in->pointer_pressed) {
        pg_run_abandon(&shell->run);
        go(shell, (uint8_t)PG_SHELL_TITLE);
        return;
    }
    memset(&none, 0, sizeof none);
    none.pointer_x = PG_POINTER_NONE;
    none.pointer_y = PG_POINTER_NONE;
    shell->demo_time += (float)seconds;
    pg_update(gh, &none, seconds);
    shell->pilot_timer -= (float)seconds;
    if (shell->pilot_timer <= 0.0f) {
        uint8_t verb;
        uint8_t param;
        shell->pilot_timer = 0.45f;
        if (pg_autopilot_choose(&shell->pilot, gh, &verb, &param)) {
            pg_action_result result;
            int slot;
            bool happened = pg_actions_apply(gh, 0u, (pg_verb)verb, param,
                                             &result);
            pg_feedback_after_verb(gh, 0u, (pg_verb)verb, param, &result,
                                   happened);
            for (slot = 0; slot < PG_TOOLBAR_SLOTS; ++slot) {
                if (pg_ui_toolbar_verb(slot) == verb) {
                    gh->ui.tool = (uint8_t)slot;
                }
            }
        }
    }
    /* The demo's actions are not the player's. */
    gh->fx.tally_actions = 0u;
    gh->fx.tally_waterings = 0u;
    gh->fx.tally_feeds = 0u;
    gh->fx.tally_leaves = 0u;
    if (pg_run_step(&shell->run, gh, seconds) ||
        shell->demo_time >= PG_SHELL_DEMO_SECONDS) {
        go(shell, (uint8_t)PG_SHELL_TITLE);
    }
}

static void step_pause(pg_shell *shell, const pg_input *in)
{
    bool greenhouse = shell->playing == (uint8_t)PG_SHELL_GREENHOUSE;
    size_t choice;

    if (in->cancel) {
        go(shell, shell->playing);
        shell->fade = 0.0f;
        return;
    }
    (void)menu_navigate(&shell->pause_menu, &PAUSE_BOX, in, &shell->hover);
    if (!menu_chosen(&PAUSE_BOX, &shell->pause_menu, in)) return;
    choice = shell->pause_menu.selected;
    if (!greenhouse && choice >= 3u) choice += 1u;   /* no "Start again" */
    switch (choice) {
    case 0: go(shell, shell->playing); shell->fade = 0.0f; break;
    case 1: shell->back = (uint8_t)PG_SHELL_PAUSE;
            go(shell, (uint8_t)PG_SHELL_HELP); break;
    case 2: shell->back = (uint8_t)PG_SHELL_PAUSE;
            go(shell, (uint8_t)PG_SHELL_SETTINGS); break;
    case 3: start_commission(shell, shell->run.commission); break;
    case 4:
        if (greenhouse) {
            pg_run_abandon(&shell->run);
            (void)pg_profile_record_run(shell->profile, &shell->run);
            shell->profile_dirty = true;
            go(shell, (uint8_t)PG_SHELL_COMMISSIONS);
        } else {
            go(shell, (uint8_t)PG_SHELL_TITLE);
        }
        break;
    default: pg_shell_request_quit(shell); break;
    }
}

static void step_results(pg_shell *shell, const pg_input *in, double seconds)
{
    pg_input none;
    memset(&none, 0, sizeof none);
    none.pointer_x = PG_POINTER_NONE;
    none.pointer_y = PG_POINTER_NONE;
    pg_update(shell->greenhouse, &none, seconds);
    if (shell->screen_time < 0.6f) return;   /* let the stars land */
    if (in->cancel) {
        go(shell, (uint8_t)PG_SHELL_COMMISSIONS);
        return;
    }
    if (in->move_x != 0) {
        shell->pause_menu.selected = in->move_x > 0 ? 1u : 0u;
    }
    (void)menu_navigate(&shell->pause_menu, &RESULTS_BOX, in, &shell->hover);
    if (!menu_chosen(&RESULTS_BOX, &shell->pause_menu, in)) return;
    if (shell->pause_menu.selected == 1u) {
        start_commission(shell, shell->run.commission);
    } else {
        go(shell, (uint8_t)PG_SHELL_COMMISSIONS);
    }
}

static void step_settings(pg_shell *shell, const pg_input *in)
{
    if (in->cancel || in->quit) {
        go(shell, shell->back);
        return;
    }
    (void)menu_navigate(&shell->settings_menu, &SETTINGS_BOX, in,
                        &shell->hover);
    if (in->move_x != 0) {
        settings_change(shell, shell->settings_menu.selected, in->move_x);
        pg_audio_push(shell->home, (uint8_t)PG_AUDIO_UI_MOVE, 0.6f, 1.0f);
        return;
    }
    if (menu_chosen(&SETTINGS_BOX, &shell->settings_menu, in)) {
        if (shell->settings_menu.selected == PG_SETTINGS_ROWS - 1u) {
            go(shell, shell->back);
        } else {
            settings_change(shell, shell->settings_menu.selected, 1);
            pg_audio_push(shell->home, (uint8_t)PG_AUDIO_UI_ACCEPT, 0.6f,
                          1.0f);
        }
    }
}

void pg_shell_step(pg_shell *shell, const pg_input *in, double seconds)
{
    bool motion;

    if (shell == NULL || in == NULL || shell->home == NULL ||
        shell->greenhouse == NULL) {
        return;
    }
    shell->screen_time += (float)seconds;
    shell->fade -= (float)seconds * 4.0f;
    if (shell->fade < 0.0f) shell->fade = 0.0f;
    if (in->any_key || in->pointer_pressed || in->pointer_moved) {
        shell->idle = 0.0f;
    } else {
        shell->idle += (float)seconds;
    }
    motion = shell->profile != NULL && shell->profile->reduce_motion;
    shell->home->fx.reduce_motion = motion;
    shell->greenhouse->fx.reduce_motion = motion;

    switch ((pg_shell_screen)shell->screen) {
    case PG_SHELL_TITLE:       step_title(shell, in); break;
    case PG_SHELL_HOME:        step_home(shell, in, seconds); break;
    case PG_SHELL_COMMISSIONS: step_commissions(shell, in); break;
    case PG_SHELL_GREENHOUSE:  step_greenhouse(shell, in, seconds); break;
    case PG_SHELL_RESULTS:     step_results(shell, in, seconds); break;
    case PG_SHELL_PAUSE:       step_pause(shell, in); break;
    case PG_SHELL_SETTINGS:    step_settings(shell, in); break;
    case PG_SHELL_DEMO:        step_demo(shell, in, seconds); break;
    case PG_SHELL_RECORDS:
    case PG_SHELL_HELP:
        if (in->cancel || in->confirm || in->pointer_pressed || in->quit ||
            in->help) {
            go(shell, shell->back);
        }
        break;
    default:
        go(shell, (uint8_t)PG_SHELL_TITLE);
        break;
    }
    /* The title and menus still let the home plant's juice settle. */
    if (shell->screen != (uint8_t)PG_SHELL_HOME) {
        pg_fx_step(&shell->home->fx, (float)seconds);
    }
}

/* ---- queries -------------------------------------------------------------- */

pg_state *pg_shell_audio_state(pg_shell *shell)
{
    if (shell == NULL) return NULL;
    switch ((pg_shell_screen)shell->screen) {
    case PG_SHELL_GREENHOUSE:
    case PG_SHELL_RESULTS:
    case PG_SHELL_DEMO:
        return shell->greenhouse;
    case PG_SHELL_PAUSE:
        return shell->playing == (uint8_t)PG_SHELL_GREENHOUSE
             ? shell->greenhouse : shell->home;
    default:
        return shell->home;
    }
}

uint32_t pg_shell_music(const pg_shell *shell)
{
    if (shell == NULL) return (uint32_t)PG_MUSIC_GROWING_DAY;
    switch ((pg_shell_screen)shell->screen) {
    case PG_SHELL_HOME:
        return pg_music_scene(shell->home);
    case PG_SHELL_GREENHOUSE:
    case PG_SHELL_DEMO:
        return pg_music_scene(shell->greenhouse);
    case PG_SHELL_PAUSE:
        return pg_music_scene(shell->playing == (uint8_t)PG_SHELL_GREENHOUSE
                              ? shell->greenhouse : shell->home);
    default:
        return (uint32_t)PG_MUSIC_GROWING_DAY;
    }
}

const char *pg_shell_backdrop(const pg_shell *shell)
{
    const pg_spot *spot;
    if (shell == NULL || shell->settings == NULL || shell->graphics == NULL) {
        return NULL;
    }
    if (!shell->settings->backdrops_enabled) return NULL;
    if (shell->profile != NULL && shell->profile->backdrop_auto &&
        shell->home != NULL && shell->home->plant_count > 0u) {
        spot = pg_content_spot(shell->home->plants[0].spot_id);
        if (spot != NULL && spot->default_scene != NULL) {
            return spot->default_scene;
        }
    }
    return pg_graphics_scene_id(shell->graphics,
                                shell->settings->backdrop_scene_id);
}

/* ---- drawing -------------------------------------------------------------- */

static void draw_image_backdrop(ki_td_soft_renderer *renderer,
                                const ki_td_view *view,
                                const kilix_asset_image *image, bool valid)
{
    if (valid && kilix_asset_image_is_valid(image)) {
        ki_td_rgba8 plate = ki_td_rgba8_make(image->pixels, (int)image->width,
                                             (int)image->height);
        ki_td_soft_rgba_backdrop(renderer, view, &plate, 1.0f);
    } else {
        pg_scene_draw_procedural(renderer, view);
    }
}

static void draw_stars(ki_td_soft_renderer *renderer, const ki_td_view *view,
                       const pg_graphics *graphics, float x, float y,
                       float size, uint8_t stars)
{
    uint8_t index;
    for (index = 0u; index < 3u; ++index) {
        pg_icon(renderer, view, graphics, (uint8_t)PG_SHEET_ICONS,
                index < stars ? (uint8_t)PG_ICON_STAR
                              : (uint8_t)PG_ICON_STAR_EMPTY,
                x + (float)index * (size + 1.0f), y, size, 1.0f);
    }
}

static void home_status(const pg_state *home, char *out, size_t capacity)
{
    const pg_plant *plant;
    const pg_species *species;
    if (home == NULL || home->plant_count == 0u) {
        (void)snprintf(out, capacity, "No plant yet. Choose one to begin.");
        return;
    }
    plant = &home->plants[0];
    species = pg_content_species(plant->species_id);
    if (plant->life_state == (uint8_t)PG_LIFE_DEAD) {
        (void)snprintf(out, capacity, "%s did not make it. Start again?",
                       plant->name);
        return;
    }
    (void)snprintf(out, capacity, "%s the %s is %s.", plant->name,
                   species != NULL ? species->common_name : "plant",
                   pg_ui_health_words(pg_plant_health(plant)));
}

static void draw_title(pg_shell *shell, ki_td_soft_renderer *renderer,
                       const ki_td_view *view, bool with_menu)
{
    const pg_graphics *g = shell->graphics;
    char status[96];
    float bob = shell->profile != NULL && shell->profile->reduce_motion
              ? 0.0f : sinf(shell->screen_time * 1.6f);

    draw_image_backdrop(renderer, view, &g->title_image, g->title_valid);
    /* The player's own plant, sitting in the dark pot on the shelf. */
    if (shell->home->plant_count > 0u &&
        shell->home->plants[0].life_state != (uint8_t)PG_LIFE_DEAD) {
        const pg_plant *plant = &shell->home->plants[0];
        (void)pg_species_sprite(renderer, view, g, plant->species_id,
                                plant->growth_stage, pg_plant_health(plant),
                                207.0f, 118.0f, 56.0f, 60.0f);
    }
    pg_text(renderer, view, 348.0f, 20.0f + bob, "Plant Grower", PG_ACCENT,
            PG_TEXT_TITLE, PG_ALIGN_CENTER);
    pg_text(renderer, view, 348.0f, 52.0f,
            "one houseplant, kept on the real clock", PG_PANEL_HI,
            PG_TEXT_SMALL, PG_ALIGN_CENTER);
    if (!with_menu) return;
    pg_panel(renderer, view, TITLE_BOX.x - 6.0f, TITLE_BOX.y - 6.0f,
             TITLE_BOX.w + 12.0f,
             (float)PG_TITLE_ITEM_COUNT * TITLE_BOX.row + 10.0f, 1.0f);
    draw_menu(renderer, view, &TITLE_BOX, TITLE_ITEMS, PG_TITLE_ITEM_COUNT,
              shell->title_menu.selected, shell->screen_time);
    home_status(shell->home, status, sizeof status);
    pg_panel(renderer, view, 8.0f, 236.0f, 464.0f, 26.0f, 1.0f);
    pg_text(renderer, view, 16.0f, 240.0f, status, PG_INK, PG_TEXT_SMALL,
            PG_ALIGN_LEFT);
    {
        char line[96];
        unsigned stars = pg_profile_total_stars(shell->profile);
        (void)snprintf(line, sizeof line,
                       "Arrows and Enter, or the mouse    %u of %u stars    "
                       "v%s", stars, (unsigned)PG_COMMISSION_COUNT * 3u,
                       PG_VERSION);
        pg_text(renderer, view, 16.0f, 251.0f, line, PG_INK_DIM,
                PG_TEXT_SMALL, PG_ALIGN_LEFT);
    }
}

static void draw_commissions(pg_shell *shell, ki_td_soft_renderer *renderer,
                             const ki_td_view *view)
{
    const pg_graphics *g = shell->graphics;
    size_t index;
    size_t selected = shell->commissions.selected % PG_COMMISSION_COUNT;
    const pg_commission *c = pg_commission_get(selected);
    bool open = pg_profile_commission_open(shell->profile, selected);
    float dx = 208.0f;
    float dw = 258.0f;
    char line[160];
    float y;

    draw_image_backdrop(renderer, view, &g->greenhouse_plate,
                        g->greenhouse_valid);
    pg_wash(renderer, view, PG_INK_SHADOW, 0.25f);
    pg_panel(renderer, view, 96.0f, 4.0f, 288.0f, 34.0f, 1.0f);
    pg_text(renderer, view, 240.0f, 8.0f, "The Greenhouse", PG_GOLD,
            PG_TEXT_BODY, PG_ALIGN_CENTER);
    pg_text(renderer, view, 240.0f, 26.0f,
            "Short commissions on a fast clock. Win a star to open the next.",
            PG_INK, PG_TEXT_SMALL, PG_ALIGN_CENTER);

    pg_panel(renderer, view, COMMISSION_BOX.x - 6.0f, COMMISSION_BOX.y - 6.0f,
             COMMISSION_BOX.w + 12.0f,
             (float)PG_COMMISSION_COUNT * COMMISSION_BOX.row + 10.0f, 1.0f);
    for (index = 0u; index < PG_COMMISSION_COUNT; ++index) {
        const pg_commission *row = pg_commission_get(index);
        float ry = COMMISSION_BOX.y + (float)index * COMMISSION_BOX.row;
        bool on = index == selected;
        bool row_open = pg_profile_commission_open(shell->profile, index);
        if (on) {
            pg_well(renderer, view, COMMISSION_BOX.x, ry, COMMISSION_BOX.w,
                    COMMISSION_BOX.row - 2.0f, PG_ACCENT_DEEP,
                    0.75f + 0.15f * sinf(shell->screen_time * 4.0f));
        }
        (void)snprintf(line, sizeof line, "%u. %s", (unsigned)index + 1u,
                       row->title);
        pg_text(renderer, view, COMMISSION_BOX.x + 6.0f, ry + 4.0f, line,
                row_open ? (on ? PG_INK : PG_INK_MUTED) : PG_INK_DIM,
                PG_TEXT_SMALL, PG_ALIGN_LEFT);
        if (row_open) {
            draw_stars(renderer, view, g, COMMISSION_BOX.x +
                       COMMISSION_BOX.w - 32.0f, ry + 2.0f, 9.0f,
                       shell->profile->best_stars[index]);
        } else {
            pg_icon(renderer, view, g, (uint8_t)PG_SHEET_ICONS,
                    (uint8_t)PG_ICON_LOCK, COMMISSION_BOX.x +
                    COMMISSION_BOX.w - 14.0f, ry + 2.0f, 11.0f, 1.0f);
        }
    }

    pg_panel(renderer, view, dx, 38.0f, dw, 168.0f, 1.0f);
    pg_text(renderer, view, dx + 10.0f, 46.0f, c->title, PG_GOLD,
            PG_TEXT_BODY, PG_ALIGN_LEFT);
    if (!open) {
        pg_icon(renderer, view, g, (uint8_t)PG_SHEET_ICONS,
                (uint8_t)PG_ICON_LOCK, dx + dw / 2.0f - 16.0f, 90.0f, 32.0f,
                1.0f);
        pg_text(renderer, view, dx + dw / 2.0f, 130.0f,
                "Earn a star on the one before to open this.", PG_INK_MUTED,
                PG_TEXT_SMALL, PG_ALIGN_CENTER);
    } else {
        const pg_species *species = pg_content_species(c->species);
        const pg_pot *pot = pg_content_pot(c->pot);
        const pg_spot *spot = pg_content_spot(c->spot);
        y = 66.0f;
        y += (float)pg_text_wrapped(renderer, view, dx + 10.0f, y, dw - 84.0f,
                                    c->brief, PG_INK, PG_TEXT_SMALL, 5) *
             pg_text_line_height(view, PG_TEXT_SMALL) + 6.0f;
        pg_run_goal_text(c, line, sizeof line);
        pg_icon(renderer, view, g, (uint8_t)PG_SHEET_ICONS,
                (uint8_t)PG_ICON_HOURGLASS, dx + 9.0f, y - 1.0f, 10.0f, 1.0f);
        y += (float)pg_text_wrapped(renderer, view, dx + 22.0f, y,
                                    dw - 96.0f, line, PG_GOLD, PG_TEXT_SMALL,
                                    3) *
             pg_text_line_height(view, PG_TEXT_SMALL) + 6.0f;
        pg_icon(renderer, view, g, (uint8_t)PG_SHEET_ICONS,
                (uint8_t)PG_ICON_BULB, dx + 9.0f, y - 1.0f, 10.0f, 1.0f);
        (void)pg_text_wrapped(renderer, view, dx + 22.0f, y, dw - 96.0f,
                              c->lesson, PG_INK_MUTED, PG_TEXT_SMALL, 4);
        /* The plant, the pot, and where it stands. */
        pg_well(renderer, view, dx + dw - 70.0f, 64.0f, 62.0f, 98.0f,
                PG_PANEL_HI, 0.6f);
        (void)pg_species_sprite(renderer, view, g, c->species,
                                pg_plant_stage_for_points(c->start_points),
                                0u, dx + dw - 66.0f, 66.0f, 54.0f, 58.0f);
        (void)pg_pot_sprite(renderer, view, g, c->pot, dx + dw - 62.0f,
                            122.0f, 46.0f, 24.0f);
        (void)snprintf(line, sizeof line, "%s",
                       species != NULL ? species->common_name : "");
        pg_text(renderer, view, dx + dw - 39.0f, 166.0f, line, PG_INK_MUTED,
                PG_TEXT_SMALL, PG_ALIGN_CENTER);
        (void)snprintf(line, sizeof line, "%s, %s",
                       pot != NULL ? pot->display_name : "",
                       spot != NULL ? spot->display_name : "");
        (void)pg_text_wrapped(renderer, view, dx + 10.0f, 166.0f, dw - 90.0f,
                              line, PG_INK_DIM, PG_TEXT_SMALL, 2);
        /* The best so far. */
        pg_text(renderer, view, dx + 10.0f, 186.0f, "Best", PG_INK_MUTED,
                PG_TEXT_SMALL, PG_ALIGN_LEFT);
        draw_stars(renderer, view, g, dx + 32.0f, 184.0f, 11.0f,
                   shell->profile->best_stars[selected]);
        (void)snprintf(line, sizeof line, "%u points",
                       (unsigned)shell->profile->best_score[selected]);
        pg_text(renderer, view, dx + 72.0f, 186.0f,
                shell->profile->best_score[selected] > 0u ? line
                                                          : "not yet played",
                PG_INK, PG_TEXT_SMALL, PG_ALIGN_LEFT);
    }

    /* The speed is the difficulty. */
    pg_panel(renderer, view, dx, 212.0f, dw, 22.0f, 1.0f);
    pg_icon(renderer, view, g, (uint8_t)PG_SHEET_ICONS,
            (uint8_t)PG_ICON_FAST, dx + 8.0f, 216.0f, 13.0f, 1.0f);
    (void)snprintf(line, sizeof line, "<  %s  >   a day passes in %u s",
                   pg_speed_name(shell->profile->speed),
                   (unsigned)(86400.0 / pg_speed_rate(shell->profile->speed)));
    pg_text(renderer, view, dx + 26.0f, 219.0f, line, PG_INK, PG_TEXT_SMALL,
            PG_ALIGN_LEFT);
    pg_text(renderer, view, 240.0f, 252.0f,
            "Up/Down: choose    Left/Right: speed    Enter: start    Esc: back",
            PG_INK_MUTED, PG_TEXT_SMALL, PG_ALIGN_CENTER);
}

static void draw_greenhouse_hud(pg_shell *shell,
                                ki_td_soft_renderer *renderer,
                                const ki_td_view *view, bool demo)
{
    const pg_graphics *g = shell->graphics;
    const pg_commission *c = pg_commission_get(shell->run.commission);
    float progress = pg_run_goal_progress(&shell->run, shell->greenhouse);
    double days = pg_run_days_elapsed(&shell->run);
    char line[96];
    float x = 166.0f;
    float w = 158.0f;

    if (c == NULL) return;
    pg_panel(renderer, view, x, 6.0f, w, 34.0f, 1.0f);
    pg_text(renderer, view, x + 7.0f, 9.0f, c->title, PG_GOLD, PG_TEXT_SMALL,
            PG_ALIGN_LEFT);
    (void)snprintf(line, sizeof line, "day %.1f of %u", days,
                   (unsigned)c->days);
    pg_text(renderer, view, x + w - 7.0f, 9.0f, line, PG_INK_MUTED,
            PG_TEXT_SMALL, PG_ALIGN_RIGHT);
    /* The deadline, filling; the goal, filling beneath it. */
    pg_bar(renderer, view, x + 7.0f, 20.0f, w - 14.0f, 2.0f,
           (float)(days / (double)c->days), PG_INK_DIM);
    pg_bar(renderer, view, x + 7.0f, 25.0f, w - 14.0f, 4.0f, progress,
           progress >= 1.0f ? PG_GOLD : PG_ACCENT);
    pg_run_goal_text(c, line, sizeof line);
    pg_text(renderer, view, x + 7.0f, 31.0f, pg_speed_name(shell->run.speed),
            PG_INK_DIM, PG_TEXT_SMALL, PG_ALIGN_LEFT);
    pg_icon(renderer, view, g, (uint8_t)PG_SHEET_ICONS,
            plant_modal_open(shell->greenhouse) ? (uint8_t)PG_ICON_PAUSE
                                                : (uint8_t)PG_ICON_HOURGLASS,
            x + w - 15.0f, 29.0f, 9.0f, 1.0f);
    if (demo) {
        float pulse = 0.6f + 0.4f * sinf(shell->demo_time * 3.0f);
        pg_panel(renderer, view, 166.0f, 44.0f, 158.0f, 16.0f, 1.0f);
        pg_text(renderer, view, 245.0f, 48.0f,
                "Demo: press any key to play", pg_mix(PG_PANEL, PG_GOLD,
                                                      pulse),
                PG_TEXT_SMALL, PG_ALIGN_CENTER);
    }
}

static void draw_intro(pg_shell *shell, ki_td_soft_renderer *renderer,
                       const ki_td_view *view)
{
    const pg_commission *c = pg_commission_get(shell->run.commission);
    char goal[160];
    float alpha = shell->intro > 0.4f ? 1.0f : shell->intro / 0.4f;
    if (c == NULL || alpha <= 0.0f) return;
    pg_wash(renderer, view, PG_INK_SHADOW, 0.35f * alpha);
    pg_panel(renderer, view, 100.0f, 90.0f, 280.0f, 76.0f, alpha);
    pg_text(renderer, view, 240.0f, 98.0f, c->title, PG_GOLD, PG_TEXT_BODY,
            PG_ALIGN_CENTER);
    pg_run_goal_text(c, goal, sizeof goal);
    (void)pg_text_wrapped(renderer, view, 112.0f, 120.0f, 256.0f, goal,
                          PG_INK, PG_TEXT_SMALL, 3);
    pg_text(renderer, view, 240.0f, 150.0f,
            "The clock starts when this closes. Enter to begin.",
            PG_INK_MUTED, PG_TEXT_SMALL, PG_ALIGN_CENTER);
}

static void draw_pause(pg_shell *shell, ki_td_soft_renderer *renderer,
                       const ki_td_view *view)
{
    bool greenhouse = shell->playing == (uint8_t)PG_SHELL_GREENHOUSE;
    size_t count = greenhouse ? 6u : 5u;
    pg_wash(renderer, view, PG_INK_SHADOW, 0.5f);
    pg_panel(renderer, view, PAUSE_BOX.x - 10.0f, PAUSE_BOX.y - 30.0f,
             PAUSE_BOX.w + 20.0f, (float)count * PAUSE_BOX.row + 40.0f, 1.0f);
    pg_icon(renderer, view, shell->graphics, (uint8_t)PG_SHEET_ICONS,
            (uint8_t)PG_ICON_PAUSE, PAUSE_BOX.x - 2.0f, PAUSE_BOX.y - 24.0f,
            14.0f, 1.0f);
    pg_text(renderer, view, PAUSE_BOX.x + 16.0f, PAUSE_BOX.y - 22.0f,
            "Paused", PG_GOLD, PG_TEXT_BODY, PG_ALIGN_LEFT);
    draw_menu(renderer, view, &PAUSE_BOX,
              greenhouse ? PAUSE_GREENHOUSE : PAUSE_HOME, count,
              shell->pause_menu.selected, shell->screen_time);
    if (!greenhouse) {
        pg_text(renderer, view, 240.0f, PAUSE_BOX.y + (float)count *
                PAUSE_BOX.row + 14.0f,
                "The plant keeps living on the real clock.", PG_INK_MUTED,
                PG_TEXT_SMALL, PG_ALIGN_CENTER);
    }
}

static void draw_results(pg_shell *shell, ki_td_soft_renderer *renderer,
                         const ki_td_view *view)
{
    const pg_run *run = &shell->run;
    const pg_commission *c = pg_commission_get(run->commission);
    const char *heading;
    const char *sub;
    char line[96];
    uint8_t index;
    float t = shell->screen_time;
    float y;

    if (run->end == (uint8_t)PG_RUN_DIED) {
        heading = "It did not make it";
        sub = "It happens. The notebook says what went wrong.";
    } else if (run->stars == 0u) {
        heading = "Time is up";
        sub = "Not this time. The plant was handed back as it was.";
    } else if (run->end == (uint8_t)PG_RUN_GOAL_MET) {
        heading = "Commission complete";
        sub = "Finished early, with time to spare.";
    } else {
        heading = "Handed back";
        sub = "The client is pleased.";
    }
    pg_wash(renderer, view, PG_INK_SHADOW, 0.5f);
    pg_panel(renderer, view, 120.0f, 30.0f, 240.0f, 206.0f, 1.0f);
    pg_text(renderer, view, 240.0f, 38.0f, c != NULL ? c->title : "",
            PG_INK_MUTED, PG_TEXT_SMALL, PG_ALIGN_CENTER);
    pg_text(renderer, view, 240.0f, 48.0f, heading, PG_GOLD, PG_TEXT_BODY,
            PG_ALIGN_CENTER);
    pg_text(renderer, view, 240.0f, 66.0f, sub, PG_INK, PG_TEXT_SMALL,
            PG_ALIGN_CENTER);
    /* Stars land one at a time, with a little overshoot. */
    for (index = 0u; index < 3u; ++index) {
        float start = 0.25f + 0.3f * (float)index;
        float k = (t - start) / 0.25f;
        float size = 26.0f;
        bool earned = index < run->stars;
        if (k > 0.0f && earned) {
            float s = k >= 1.0f ? 1.0f : k;
            float pop = 1.0f + 0.35f * sinf(s * 3.14159f);
            size = 26.0f * (k >= 1.0f ? 1.0f : pop);
        }
        pg_icon(renderer, view, shell->graphics, (uint8_t)PG_SHEET_ICONS,
                earned && k > 0.0f ? (uint8_t)PG_ICON_STAR
                                   : (uint8_t)PG_ICON_STAR_EMPTY,
                240.0f - 45.0f + (float)index * 30.0f - size / 2.0f + 13.0f,
                92.0f - size / 2.0f, size, 1.0f);
    }
    y = 112.0f;
    (void)snprintf(line, sizeof line, "%u / 1000", (unsigned)run->care_score);
    pg_text(renderer, view, 140.0f, y, "How well it was kept", PG_INK_MUTED,
            PG_TEXT_SMALL, PG_ALIGN_LEFT);
    pg_text(renderer, view, 340.0f, y, line, PG_INK, PG_TEXT_SMALL,
            PG_ALIGN_RIGHT);
    pg_bar(renderer, view, 140.0f, y + 10.0f, 200.0f, 3.0f,
           (float)run->care_score / 1000.0f * (t < 1.2f ? t / 1.2f : 1.0f),
           PG_ACCENT);
    y += 18.0f;
    (void)snprintf(line, sizeof line, "+%u", (unsigned)run->goal_bonus);
    pg_text(renderer, view, 140.0f, y, "Goal", PG_INK_MUTED, PG_TEXT_SMALL,
            PG_ALIGN_LEFT);
    pg_text(renderer, view, 340.0f, y, run->goal_bonus > 0u ? line : "missed",
            run->goal_bonus > 0u ? PG_INK : PG_WARN, PG_TEXT_SMALL,
            PG_ALIGN_RIGHT);
    y += 11.0f;
    (void)snprintf(line, sizeof line, "+%u", (unsigned)run->time_bonus);
    pg_text(renderer, view, 140.0f, y, "Time to spare", PG_INK_MUTED,
            PG_TEXT_SMALL, PG_ALIGN_LEFT);
    pg_text(renderer, view, 340.0f, y, line, PG_INK, PG_TEXT_SMALL,
            PG_ALIGN_RIGHT);
    y += 11.0f;
    (void)snprintf(line, sizeof line, "%s", pg_speed_name(run->speed));
    pg_text(renderer, view, 140.0f, y, "Speed", PG_INK_MUTED, PG_TEXT_SMALL,
            PG_ALIGN_LEFT);
    pg_text(renderer, view, 340.0f, y, line, PG_INK, PG_TEXT_SMALL,
            PG_ALIGN_RIGHT);
    y += 11.0f;
    (void)snprintf(line, sizeof line, "%u action%s", (unsigned)run->verbs_used,
                   run->verbs_used == 1u ? "" : "s");
    pg_text(renderer, view, 140.0f, y, "You did", PG_INK_MUTED, PG_TEXT_SMALL,
            PG_ALIGN_LEFT);
    pg_text(renderer, view, 340.0f, y, line, PG_INK, PG_TEXT_SMALL,
            PG_ALIGN_RIGHT);
    y += 16.0f;
    (void)snprintf(line, sizeof line, "%u", (unsigned)run->score);
    pg_text(renderer, view, 140.0f, y, "Score", PG_GOLD, PG_TEXT_BODY,
            PG_ALIGN_LEFT);
    pg_text(renderer, view, 340.0f, y, line, PG_GOLD, PG_TEXT_BODY,
            PG_ALIGN_RIGHT);
    if (shell->new_best && run->score > 0u) {
        float pulse = 0.5f + 0.5f * sinf(t * 5.0f);
        pg_text(renderer, view, 340.0f, y + 17.0f, "a new best",
                pg_mix(PG_ACCENT, PG_INK, pulse), PG_TEXT_SMALL,
                PG_ALIGN_RIGHT);
    }
    /* Two buttons, side by side. */
    for (index = 0u; index < 2u; ++index) {
        float bx = 140.0f + (float)index * 104.0f;
        bool on = shell->pause_menu.selected == index;
        pg_button(renderer, view, bx, 212.0f, 96.0f, 16.0f, on ? 1 : 0);
        pg_text(renderer, view, bx + 48.0f, 216.0f, RESULTS_ITEMS[index],
                on ? PG_INK : PG_INK_MUTED, PG_TEXT_SMALL, PG_ALIGN_CENTER);
    }
}

static void draw_settings(pg_shell *shell, ki_td_soft_renderer *renderer,
                          const ki_td_view *view)
{
    static const char *const LABELS[PG_SETTINGS_ROWS] = {
        "Volume", "Music", "Sound effects", "Room", "Plant faces",
        "Reduce motion", "Greenhouse speed", "Pad buttons", "Done"
    };
    const pg_settings *s = shell->settings;
    const pg_profile *p = shell->profile;
    size_t row;

    pg_wash(renderer, view, PG_INK_SHADOW, 0.5f);
    pg_panel(renderer, view, SETTINGS_BOX.x - 10.0f, SETTINGS_BOX.y - 30.0f,
             SETTINGS_BOX.w + 20.0f,
             (float)PG_SETTINGS_ROWS * SETTINGS_BOX.row + 56.0f, 1.0f);
    pg_icon(renderer, view, shell->graphics, (uint8_t)PG_SHEET_ICONS,
            (uint8_t)PG_ICON_COG, SETTINGS_BOX.x - 2.0f, SETTINGS_BOX.y - 24.0f,
            14.0f, 1.0f);
    pg_text(renderer, view, SETTINGS_BOX.x + 16.0f, SETTINGS_BOX.y - 22.0f,
            "Settings", PG_GOLD, PG_TEXT_BODY, PG_ALIGN_LEFT);
    for (row = 0u; row < PG_SETTINGS_ROWS; ++row) {
        float y = SETTINGS_BOX.y + (float)row * SETTINGS_BOX.row;
        bool on = row == shell->settings_menu.selected;
        char value[48];
        value[0] = '\0';
        if (on) {
            pg_well(renderer, view, SETTINGS_BOX.x, y, SETTINGS_BOX.w,
                    SETTINGS_BOX.row - 2.0f, PG_ACCENT_DEEP, 0.8f);
        }
        pg_text(renderer, view, SETTINGS_BOX.x + 8.0f, y + 4.0f, LABELS[row],
                on ? PG_INK : PG_INK_MUTED, PG_TEXT_SMALL, PG_ALIGN_LEFT);
        switch (row) {
        case 0: case 1: case 2: {
            uint16_t gain = row == 0u ? s->master_gain_l
                          : (row == 1u ? s->music_gain_l : s->sfx_gain_l);
            float f = (float)gain / (float)PG_LEVEL_MAX;
            pg_bar(renderer, view, SETTINGS_BOX.x + 130.0f, y + 5.0f, 90.0f,
                   4.0f, f, PG_ACCENT);
            (void)snprintf(value, sizeof value, "%u",
                           (unsigned)((gain * 10u + PG_LEVEL_MAX / 2u) /
                                      PG_LEVEL_MAX));
            break;
        }
        case 3: {
            int choice = backdrop_choice(shell);
            int scenes = (int)pg_graphics_scene_count(shell->graphics);
            if (choice == 0) {
                (void)snprintf(value, sizeof value, "Follows the plant");
            } else if (choice == scenes + 1) {
                (void)snprintf(value, sizeof value, "Plain");
            } else {
                (void)snprintf(value, sizeof value, "%s",
                               shell->graphics->scenes[choice - 1].name);
            }
            break;
        }
        case 4: (void)snprintf(value, sizeof value, "%s",
                               s->faces_enabled ? "On" : "Off"); break;
        case 5: (void)snprintf(value, sizeof value, "%s",
                               p->reduce_motion ? "On" : "Off"); break;
        case 6: (void)snprintf(value, sizeof value, "%s",
                               pg_speed_name(p->speed)); break;
        case 7: (void)snprintf(value, sizeof value, "%s",
                               pg_pad_layout_name(p->pad_layout)); break;
        default: break;
        }
        if (value[0] != '\0') {
            pg_text(renderer, view, SETTINGS_BOX.x + SETTINGS_BOX.w - 8.0f,
                    y + 4.0f, value, on ? PG_GOLD : PG_INK, PG_TEXT_SMALL,
                    PG_ALIGN_RIGHT);
        }
    }
    pg_text(renderer, view, 240.0f,
            SETTINGS_BOX.y + (float)PG_SETTINGS_ROWS * SETTINGS_BOX.row + 8.0f,
            "Up/Down: choose    Left/Right: change    Esc: done",
            PG_INK_MUTED, PG_TEXT_SMALL, PG_ALIGN_CENTER);
}

static void draw_records(pg_shell *shell, ki_td_soft_renderer *renderer,
                         const ki_td_view *view)
{
    const pg_profile *p = shell->profile;
    char line[96];
    size_t index;
    struct { const char *label; uint32_t value; } rows[8];
    float y;

    rows[0].label = "Sessions";            rows[0].value = p->sessions;
    rows[1].label = "Minutes played";      rows[1].value = p->seconds_played / 60u;
    rows[2].label = "Things done";         rows[2].value = p->actions;
    rows[3].label = "Waterings";           rows[3].value = p->waterings;
    rows[4].label = "Feeds";               rows[4].value = p->feeds;
    rows[5].label = "New leaves seen";     rows[5].value = p->leaves_seen;
    rows[6].label = "Plants started";      rows[6].value = p->plants_started;
    rows[7].label = "Commissions won";     rows[7].value = p->commissions_won;

    pg_wash(renderer, view, PG_INK_SHADOW, 0.5f);
    pg_panel(renderer, view, 30.0f, 14.0f, 420.0f, 236.0f, 1.0f);
    pg_icon(renderer, view, shell->graphics, (uint8_t)PG_SHEET_ICONS,
            (uint8_t)PG_ICON_STAR, 40.0f, 20.0f, 16.0f, 1.0f);
    pg_text(renderer, view, 62.0f, 22.0f, "Records", PG_GOLD, PG_TEXT_BODY,
            PG_ALIGN_LEFT);
    y = 48.0f;
    for (index = 0u; index < 8u; ++index) {
        (void)snprintf(line, sizeof line, "%u", (unsigned)rows[index].value);
        pg_text(renderer, view, 44.0f, y, rows[index].label, PG_INK_MUTED,
                PG_TEXT_SMALL, PG_ALIGN_LEFT);
        pg_text(renderer, view, 190.0f, y, line, PG_INK, PG_TEXT_SMALL,
                PG_ALIGN_RIGHT);
        y += 13.0f;
    }
    if (shell->home->plant_count > 0u) {
        const pg_plant *plant = &shell->home->plants[0];
        (void)snprintf(line, sizeof line, "%s: %u leaves, %u flowers",
                       plant->name, (unsigned)plant->leaf_count,
                       (unsigned)plant->flower_count);
        (void)pg_text_wrapped(renderer, view, 44.0f, y + 8.0f, 150.0f, line,
                              PG_ACCENT, PG_TEXT_SMALL, 3);
    }
    pg_text(renderer, view, 214.0f, 48.0f, "Greenhouse bests", PG_GOLD,
            PG_TEXT_SMALL, PG_ALIGN_LEFT);
    y = 62.0f;
    for (index = 0u; index < PG_COMMISSION_COUNT; ++index) {
        const pg_commission *c = pg_commission_get(index);
        bool open = pg_profile_commission_open(p, index);
        pg_text(renderer, view, 214.0f, y + 2.0f, open ? c->title : "? ? ?",
                open ? PG_INK : PG_INK_DIM, PG_TEXT_SMALL, PG_ALIGN_LEFT);
        if (open) {
            draw_stars(renderer, view, shell->graphics, 344.0f, y, 9.0f,
                       p->best_stars[index]);
            if (p->best_score[index] > 0u) {
                (void)snprintf(line, sizeof line, "%u",
                               (unsigned)p->best_score[index]);
            } else {
                (void)snprintf(line, sizeof line, "-");
            }
            pg_text(renderer, view, 438.0f, y + 2.0f, line, PG_INK_MUTED,
                    PG_TEXT_SMALL, PG_ALIGN_RIGHT);
        }
        y += 18.0f;
    }
    (void)snprintf(line, sizeof line, "%u of %u stars",
                   pg_profile_total_stars(p), (unsigned)PG_COMMISSION_COUNT *
                                              3u);
    pg_text(renderer, view, 438.0f, y + 6.0f, line, PG_GOLD, PG_TEXT_SMALL,
            PG_ALIGN_RIGHT);
    pg_text(renderer, view, 240.0f, 236.0f, "Any key to go back", PG_INK_DIM,
            PG_TEXT_SMALL, PG_ALIGN_CENTER);
}

static bool render_play(pg_shell *shell, ki_td_soft_renderer *renderer,
                        pg_render_result *result, uint8_t playing)
{
    bool greenhouse = playing == (uint8_t)PG_SHELL_GREENHOUSE ||
                      playing == (uint8_t)PG_SHELL_DEMO;
    shell->graphics->greenhouse_active = greenhouse;
    return pg_render(renderer, greenhouse ? shell->greenhouse : shell->home,
                     shell->graphics, result);
}

bool pg_shell_render(pg_shell *shell, ki_td_soft_renderer *renderer,
                     pg_render_result *result)
{
    ki_td_view view;
    uint8_t screen;
    bool menu_backdrop = false;

    if (shell == NULL || renderer == NULL || shell->graphics == NULL) {
        return false;
    }
    if (!pg_render_fit_view(&view, ki_td_soft_width(renderer),
                            ki_td_soft_height(renderer))) {
        return false;
    }
    screen = shell->screen;
    switch ((pg_shell_screen)screen) {
    case PG_SHELL_HOME:
    case PG_SHELL_GREENHOUSE:
    case PG_SHELL_DEMO:
    case PG_SHELL_RESULTS:
        if (!render_play(shell, renderer, result,
                         screen == (uint8_t)PG_SHELL_RESULTS
                         ? (uint8_t)PG_SHELL_GREENHOUSE : screen)) {
            return false;
        }
        break;
    case PG_SHELL_PAUSE:
        if (!render_play(shell, renderer, result, shell->playing)) {
            return false;
        }
        break;
    case PG_SHELL_SETTINGS:
    case PG_SHELL_HELP:
        if (shell->back == (uint8_t)PG_SHELL_PAUSE) {
            if (!render_play(shell, renderer, result, shell->playing)) {
                return false;
            }
        } else {
            menu_backdrop = true;
        }
        break;
    default:
        menu_backdrop = true;
        break;
    }
    if (menu_backdrop) {
        ki_td_soft_clear(renderer, PG_INK_SHADOW);
        if (result != NULL) {
            memset(result, 0, sizeof *result);
            result->view = view;
            result->full_frame = true;
        }
    }

    switch ((pg_shell_screen)screen) {
    case PG_SHELL_TITLE:
        draw_title(shell, renderer, &view, true);
        break;
    case PG_SHELL_COMMISSIONS:
        draw_commissions(shell, renderer, &view);
        break;
    case PG_SHELL_GREENHOUSE:
        draw_greenhouse_hud(shell, renderer, &view, false);
        if (shell->intro > 0.0f) draw_intro(shell, renderer, &view);
        break;
    case PG_SHELL_DEMO:
        draw_greenhouse_hud(shell, renderer, &view, true);
        break;
    case PG_SHELL_RESULTS:
        draw_greenhouse_hud(shell, renderer, &view, false);
        draw_results(shell, renderer, &view);
        break;
    case PG_SHELL_PAUSE:
        if (shell->playing == (uint8_t)PG_SHELL_GREENHOUSE) {
            draw_greenhouse_hud(shell, renderer, &view, false);
        }
        draw_pause(shell, renderer, &view);
        break;
    case PG_SHELL_SETTINGS:
        if (menu_backdrop) draw_title(shell, renderer, &view, false);
        draw_settings(shell, renderer, &view);
        break;
    case PG_SHELL_RECORDS:
        draw_title(shell, renderer, &view, false);
        draw_records(shell, renderer, &view);
        break;
    case PG_SHELL_HELP:
        if (menu_backdrop) draw_title(shell, renderer, &view, false);
        pg_ui_draw_help_card(renderer, &view);
        break;
    default:
        break;
    }
    if (shell->fade > 0.0f) {
        pg_wash(renderer, &view, PG_INK_SHADOW, shell->fade);
    }
    if (result != NULL) result->full_frame = true;
    return true;
}
