/*
 * pg_ui — see pg_ui.h. Screens, focus, and words instead of numbers.
 *
 * 0.2 rebuilt the plant screen around three regions:
 *
 *   - a nameplate, top left: who this is and how old;
 *   - the clipboard, the right-hand column: readings as words with a thin
 *     bar under each, then the notebook, where every verb answers you and
 *     where the plant's own news turns up;
 *   - the toolbar along the bottom: the ten things you reach for most, each
 *     a picture from the tools sheet with its key beside it, clickable.
 *
 * Everything else -- the 25 verbs, the pots, the spots and the water
 * sources -- is one keypress away in the action list, and the list says what
 * each verb is for and, when it would be wrong right now, why. Nothing is
 * greyed out, because a greyed-out action teaches nothing (D-019).
 *
 * Every player-visible string in this file is scanned against the myth
 * blocklist by tests/test_content.py.
 */
#include "pg_ui.h"

#include "pg_actions.h"
#include "pg_advice.h"
#include "pg_calendar.h"
#include "pg_care.h"
#include "pg_content.h"
#include "pg_feedback.h"
#include "pg_plant.h"
#include "pg_scene.h"
#include "pg_sim.h"
#include "pg_state.h"
#include "pg_theme.h"

#include "kilix_top_down_soft.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

/* The HUD column.
 *
 * panel_side was documented as existing "for scenes that put the plant on the
 * right" -- but no scene can move the plant. PG_POT_CX is a compile-time
 * constant from layout.json and the stage invariant is that a plate may align
 * itself and may not move the composite, so the case this field was built for
 * cannot arise. The plant wins: dressing is what a panel is allowed to cover.
 * pg_ui_panel_clears_plant() below is what stops a left panel being chosen
 * wrongly again. */
#define PG_UI_PANEL_W  (PG_LOGICAL_WIDTH - PG_PANEL_X - 6)
#define PG_UI_PANEL_LEFT_X 6
#define PG_UI_PANEL_Y  6

/* The toolbar strip along the bottom of the stage. */
#define PG_TB_Y      242
#define PG_TB_H      24
#define PG_TB_X0     8
#define PG_TB_SLOT   23
#define PG_TB_BUTTON 21

#define PG_NO_VERB 0xffu

bool pg_ui_panel_clears_plant(int panel_side, int pot_width)
{
    int half = pot_width / 2;
    int plant_lo = PG_POT_CX - half;
    int plant_hi = PG_POT_CX + half;
    int panel_lo = panel_side == (int)PG_PANEL_LEFT
                 ? PG_UI_PANEL_LEFT_X : PG_PANEL_X;
    int panel_hi = panel_lo + PG_UI_PANEL_W;

    return panel_hi <= plant_lo || panel_lo >= plant_hi;
}

/* ---- the toolbar --------------------------------------------------------- */

typedef struct pg_tool_slot {
    uint8_t verb;        /* pg_verb, or PG_NO_VERB for "more" */
    uint8_t icon;        /* tools-sheet cell */
    const char *key;
    const char *label;
} pg_tool_slot;

static const pg_tool_slot PG_TOOLBAR[PG_TOOLBAR_SLOTS] = {
    { PG_VERB_CHECK_SOIL,       PG_TOOL_PROBE,  "C", "Check the soil" },
    { PG_VERB_LIFT_POT,         PG_TOOL_POT,    "L", "Lift the pot" },
    { PG_VERB_WATER_THOROUGHLY, PG_TOOL_CAN,    "W", "Water thoroughly" },
    { PG_VERB_FEED_HALF,        PG_TOOL_FEED,   "F", "Feed, half strength" },
    { PG_VERB_MIST,             PG_TOOL_MISTER, "M", "Mist" },
    { PG_VERB_ROTATE,           PG_TOOL_LAMP,   "R", "Rotate a quarter turn" },
    { PG_VERB_WIPE,             PG_TOOL_CLOTH,  "P", "Wipe the leaves" },
    { PG_VERB_TRIM,             PG_TOOL_SNIPS,  "T", "Trim damaged tissue" },
    { PG_VERB_EMPTY_SAUCER,     PG_TOOL_SAUCER, "D", "Empty the saucer" },
    { PG_NO_VERB,               PG_TOOL_TROWEL, "Tab", "Everything else..." }
};

int pg_ui_toolbar_hit(int x, int y)
{
    int slot;

    if (y < PG_TB_Y || y >= PG_TB_Y + PG_TB_H) return -1;
    if (x < PG_TB_X0) return -1;
    slot = (x - PG_TB_X0) / PG_TB_SLOT;
    if (slot >= PG_TOOLBAR_SLOTS) return -1;
    if ((x - PG_TB_X0) % PG_TB_SLOT > PG_TB_BUTTON) return -1;
    return slot;
}

uint8_t pg_ui_toolbar_verb(int slot)
{
    if (slot < 0 || slot >= PG_TOOLBAR_SLOTS) return PG_NO_VERB;
    return PG_TOOLBAR[slot].verb;
}

/* ---- the action list ------------------------------------------------------
 *
 * Every verb, in an order that reads as a routine: look, water, feed, tend,
 * then the big decisions. */
static const uint8_t PG_VERB_ORDER[PG_VERB_COUNT] = {
    PG_VERB_CHECK_SOIL, PG_VERB_LIFT_POT, PG_VERB_LOOK_CLOSELY,
    PG_VERB_READ_LABEL, PG_VERB_WATER_THOROUGHLY, PG_VERB_WATER_SOURCE,
    PG_VERB_WATER_SIP, PG_VERB_BOTTOM_SOAK, PG_VERB_EMPTY_SAUCER,
    PG_VERB_SLEEVE_LIFT, PG_VERB_SLEEVE_RETURN, PG_VERB_FEED_QUARTER,
    PG_VERB_FEED_HALF, PG_VERB_FEED_FULL, PG_VERB_FLUSH, PG_VERB_MIST,
    PG_VERB_ROTATE, PG_VERB_WIPE, PG_VERB_TRIM, PG_VERB_TREAT_PESTS,
    PG_VERB_MOVE, PG_VERB_REPOT, PG_VERB_REPOT_TWO_STEP,
    PG_VERB_REPOT_GRAVEL, PG_VERB_CUTTING
};

/* Which verbs need a second choice before they can happen. */
static bool verb_needs_param(uint8_t verb)
{
    return verb == (uint8_t)PG_VERB_MOVE || verb == (uint8_t)PG_VERB_REPOT ||
           verb == (uint8_t)PG_VERB_REPOT_TWO_STEP ||
           verb == (uint8_t)PG_VERB_REPOT_GRAVEL ||
           verb == (uint8_t)PG_VERB_WATER_SOURCE;
}

static size_t picker_count(uint8_t verb)
{
    if (verb == (uint8_t)PG_VERB_MOVE) return (size_t)PG_SPOT_COUNT;
    if (verb == (uint8_t)PG_VERB_WATER_SOURCE) return 4u;
    return (size_t)PG_POT_COUNT;
}

static const char *picker_label(uint8_t verb, size_t index)
{
    static const char *const SOURCES[4] = {
        "Tap water", "Filtered water", "Distilled water", "Rain water"
    };
    if (verb == (uint8_t)PG_VERB_MOVE) {
        const pg_spot *spot = pg_content_spot((uint8_t)index);
        return spot != NULL ? spot->display_name : "";
    }
    if (verb == (uint8_t)PG_VERB_WATER_SOURCE) {
        return index < 4u ? SOURCES[index] : "";
    }
    {
        const pg_pot *pot = pg_content_pot((uint8_t)index);
        return pot != NULL ? pot->display_name : "";
    }
}

static void open_picker(pg_ui_state *ui, uint8_t verb)
{
    ui->picker_open = true;
    ui->picker_verb = verb;
    kilix_ui_focus_init(&ui->picker, picker_count(verb), 8u);
}

static void request(pg_ui_state *ui, uint8_t verb, uint8_t param)
{
    ui->request_verb = verb;
    ui->request_param = param;
}

/* A verb chosen from the toolbar, the list or a key: either it happens now,
 * or it needs a pot, a spot or a source first. */
static void choose_verb(pg_ui_state *ui, const pg_state *state, uint8_t verb)
{
    if (verb >= (uint8_t)PG_VERB_COUNT) return;
    /* The sleeve is one key for two verbs: lift if it is in, return if not. */
    if (verb == (uint8_t)PG_VERB_SLEEVE_LIFT && state != NULL &&
        state->plant_count > 0u &&
        state->plants[0].pot_id == (uint8_t)PG_POT_NURSERY) {
        verb = (uint8_t)PG_VERB_SLEEVE_RETURN;
    }
    if (verb_needs_param(verb)) {
        open_picker(ui, verb);
        return;
    }
    request(ui, verb, 0u);
}

/* ---- lifecycle ------------------------------------------------------------ */

void pg_ui_init(pg_ui_state *ui)
{
    if (ui == NULL) return;
    memset(ui, 0, sizeof *ui);
    ui->screen = (uint8_t)PG_SCREEN_PLANT;
    ui->previous = (uint8_t)PG_SCREEN_PLANT;
    ui->tool = 2u;                       /* the watering can */
    ui->hover_tool = -1;
    ui->request_verb = PG_NO_VERB;
    kilix_ui_focus_init(&ui->actions, (size_t)PG_VERB_COUNT, 11u);
    kilix_ui_focus_init(&ui->chooser, (size_t)PG_SPECIES_COUNT, 4u);
    kilix_ui_focus_init(&ui->journal, (size_t)PG_JOURNAL_REPORT_MAX, 10u);
    kilix_ui_focus_init(&ui->calendar, 42u, 42u);
    kilix_ui_focus_init(&ui->picker, (size_t)PG_POT_COUNT, 8u);
}

void pg_ui_goto(pg_ui_state *ui, uint8_t screen)
{
    if (ui == NULL || screen >= (uint8_t)PG_SCREEN_COUNT) return;
    if (screen == ui->screen) return;
    ui->previous = ui->screen;
    ui->screen = screen;
    ui->verbs_open = false;
    ui->picker_open = false;
}

void pg_ui_back(pg_ui_state *ui)
{
    if (ui == NULL) return;
    /* The two screens that are not dismissible: a damaged store and a dead
     * plant both need a decision, and Cancel is not one. */
    if (ui->screen == (uint8_t)PG_SCREEN_DAMAGED ||
        ui->screen == (uint8_t)PG_SCREEN_REPLANT) {
        return;
    }
    ui->screen = ui->previous;
    ui->previous = (uint8_t)PG_SCREEN_PLANT;
}

uint8_t pg_ui_entry_screen(const pg_state *state, uint8_t store_status)
{
    if (store_status == (uint8_t)PG_STORE_DAMAGED) {
        return (uint8_t)PG_SCREEN_DAMAGED;   /* never silently wipe */
    }
    /* A first run chooses its plant. pg_init seeds a nursery pothos so the
     * record is always valid, which made `plant_count == 0` -- the only test
     * here until 0.2 -- unreachable: every new player got that pothos and
     * never saw the chooser. The store knows it is a first run; ask it. */
    if (state == NULL || state->plant_count == 0u ||
        store_status == (uint8_t)PG_STORE_FIRST_RUN) {
        return (uint8_t)PG_SCREEN_CHOOSER;
    }
    if (state->replant_offered) {
        return (uint8_t)PG_SCREEN_REPLANT;
    }
    return (uint8_t)PG_SCREEN_PLANT;
}

/* ---- readings, not numbers ---------------------------------------------- */

const char *pg_ui_moisture_words(uint16_t level_l)
{
    if (level_l >= 9000u) return "soaked";
    if (level_l >= 7000u) return "wet";
    if (level_l >= 4500u) return "damp";
    if (level_l >= 2500u) return "drying";
    if (level_l >= 1200u) return "dry at 2 cm";
    return "bone dry";
}

const char *pg_ui_light_words(uint8_t light_band, uint16_t dli_c)
{
    if (dli_c == 0u) return "dark";
    switch (light_band) {
    case PG_LIGHT_LOW:    return "dim";
    case PG_LIGHT_MEDIUM: return "soft";
    case PG_LIGHT_BRIGHT_INDIRECT: return "bright";
    case PG_LIGHT_DIRECT: return "direct sun";
    default:              return "soft";
    }
}

const char *pg_ui_humidity_words(uint8_t rh_pct)
{
    if (rh_pct >= 70u) return "muggy";
    if (rh_pct >= 55u) return "comfy";
    if (rh_pct >= 40u) return "dryish";
    if (rh_pct >= 30u) return "dry";
    return "very dry";
}

const char *pg_ui_health_words(uint8_t health)
{
    switch (health) {
    case PG_HEALTH_THRIVING:   return "thriving";
    case PG_HEALTH_HEALTHY:    return "well";
    case PG_HEALTH_THIRSTY:    return "thirsty";
    case PG_HEALTH_DISTRESSED: return "poorly";
    case PG_HEALTH_CRITICAL:   return "failing";
    case PG_HEALTH_DEAD:       return "gone";
    default:                   return "well";
    }
}

static const char *food_words(uint16_t nutrition)
{
    if (nutrition >= 7000u) return "well fed";
    if (nutrition >= 4000u) return "fine";
    if (nutrition >= 2000u) return "running low";
    return "hungry";
}

/* ---- input --------------------------------------------------------------- */

static kilix_ui_focus *active_focus(pg_ui_state *ui)
{
    switch ((pg_screen)ui->screen) {
    case PG_SCREEN_CHOOSER:  return &ui->chooser;
    case PG_SCREEN_JOURNAL:
    case PG_SCREEN_AWAY:     return &ui->journal;
    case PG_SCREEN_CALENDAR: return &ui->calendar;
    default:                 return NULL;
    }
}

/* The action list's geometry, shared by drawing and hit-testing. */
#define PG_VL_X 34
#define PG_VL_Y 22
#define PG_VL_W 412
#define PG_VL_H 214
#define PG_VL_ROW 16
#define PG_VL_LIST_W 178

static int verb_list_hit(const pg_ui_state *ui, int x, int y)
{
    int row;
    if (x < PG_VL_X + 6 || x >= PG_VL_X + 6 + PG_VL_LIST_W) return -1;
    if (y < PG_VL_Y + 22) return -1;
    row = (y - (PG_VL_Y + 22)) / PG_VL_ROW;
    if (row < 0 || (size_t)row >= ui->actions.page_size) return -1;
    if ((size_t)row + ui->actions.first_visible >= (size_t)PG_VERB_COUNT) {
        return -1;
    }
    return (int)((size_t)row + ui->actions.first_visible);
}

/* The chooser's card geometry. */
#define PG_CARD_W 106
#define PG_CARD_H 168
#define PG_CARD_Y 44
#define PG_CARD_GAP 8
static int card_x(size_t index)
{
    int total = PG_SPECIES_COUNT * PG_CARD_W + (PG_SPECIES_COUNT - 1) * PG_CARD_GAP;
    return (PG_LOGICAL_WIDTH - total) / 2 + (int)index * (PG_CARD_W + PG_CARD_GAP);
}

static int card_hit(int x, int y)
{
    size_t index;
    if (y < PG_CARD_Y || y >= PG_CARD_Y + PG_CARD_H) return -1;
    for (index = 0u; index < 4u; ++index) {
        int left = card_x(index);
        if (x >= left && x < left + PG_CARD_W) return (int)index;
    }
    return -1;
}

static void chooser_advance(pg_ui_state *ui)
{
    if (ui->chooser_step == (uint8_t)PG_CHOOSER_SPECIES) {
        ui->chooser_species = (uint8_t)ui->chooser.selected;
        ui->chooser_step = (uint8_t)PG_CHOOSER_POT;
        kilix_ui_focus_init(&ui->chooser, (size_t)PG_POT_COUNT, 4u);
    } else if (ui->chooser_step == (uint8_t)PG_CHOOSER_POT) {
        ui->chooser_pot = (uint8_t)ui->chooser.selected;
        ui->chooser_step = (uint8_t)PG_CHOOSER_CONFIRM;
    }
}

bool pg_ui_input(pg_ui_state *ui, const pg_input *in, const pg_state *state)
{
    kilix_ui_focus *focus;
    bool pointer_valid;

    if (ui == NULL || in == NULL) return false;
    pointer_valid = in->pointer_x != PG_POINTER_NONE &&
                    in->pointer_y != PG_POINTER_NONE;

    /* The help card sits over everything and any key dismisses it. */
    if (ui->help_open) {
        if (in->help || in->cancel || in->confirm || in->pointer_pressed ||
            in->quit) {
            ui->help_open = false;
            return true;
        }
        return in->any_key;
    }

    /* A picker is a modal over the action list or the plant. */
    if (ui->picker_open) {
        if (in->cancel || in->quit) {
            ui->picker_open = false;
            return true;
        }
        if (in->move_y != 0 || in->menu_delta != 0) {
            int delta = in->move_y != 0 ? in->move_y : -in->menu_delta;
            (void)kilix_ui_focus_apply(&ui->picker, delta < 0
                                       ? KILIX_UI_ACTION_UP
                                       : KILIX_UI_ACTION_DOWN, NULL);
            return true;
        }
        if (in->pointer_pressed && pointer_valid) {
            int row = (in->pointer_y - 96) / 16;
            if (in->pointer_x >= 150 && in->pointer_x < 330 && row >= 0 &&
                (size_t)row < ui->picker.item_count && in->pointer_y >= 96) {
                ui->picker.selected = (size_t)row;
                request(ui, ui->picker_verb, (uint8_t)row);
                ui->picker_open = false;
                ui->verbs_open = false;
            }
            return true;
        }
        if (in->pointer_moved && pointer_valid && in->pointer_y >= 96) {
            int row = (in->pointer_y - 96) / 16;
            if (in->pointer_x >= 150 && in->pointer_x < 330 && row >= 0 &&
                (size_t)row < ui->picker.item_count) {
                ui->picker.selected = (size_t)row;
            }
        }
        if (in->confirm) {
            request(ui, ui->picker_verb, (uint8_t)ui->picker.selected);
            ui->picker_open = false;
            ui->verbs_open = false;
            return true;
        }
        return in->any_key;
    }

    /* The action list. */
    if (ui->verbs_open) {
        if (in->cancel || in->open_actions || in->quit) {
            ui->verbs_open = false;
            return true;
        }
        if (in->move_y != 0 || in->menu_delta != 0) {
            int delta = in->move_y != 0 ? in->move_y : -in->menu_delta;
            (void)kilix_ui_focus_apply(&ui->actions, delta < 0
                                       ? KILIX_UI_ACTION_UP
                                       : KILIX_UI_ACTION_DOWN, NULL);
            return true;
        }
        if (pointer_valid && (in->pointer_moved || in->pointer_pressed)) {
            int hit = verb_list_hit(ui, in->pointer_x, in->pointer_y);
            if (hit >= 0) {
                ui->actions.selected = (size_t)hit;
                if (in->pointer_pressed) {
                    choose_verb(ui, state, PG_VERB_ORDER[hit]);
                    if (!ui->picker_open) ui->verbs_open = false;
                }
                return true;
            }
            if (in->pointer_pressed &&
                (in->pointer_x < PG_VL_X || in->pointer_x >= PG_VL_X + PG_VL_W ||
                 in->pointer_y < PG_VL_Y || in->pointer_y >= PG_VL_Y + PG_VL_H)) {
                ui->verbs_open = false;
                return true;
            }
        }
        if (in->confirm) {
            choose_verb(ui, state, PG_VERB_ORDER[ui->actions.selected %
                                                 (size_t)PG_VERB_COUNT]);
            if (!ui->picker_open) ui->verbs_open = false;
            return true;
        }
        return in->any_key || in->pointer_pressed;
    }

    /* The two toggles are always available and always consumed. */
    if (in->toggle_calendar) {
        pg_ui_goto(ui, ui->screen == (uint8_t)PG_SCREEN_CALENDAR
                       ? (uint8_t)PG_SCREEN_PLANT : (uint8_t)PG_SCREEN_CALENDAR);
        return true;
    }
    if (in->toggle_journal) {
        pg_ui_goto(ui, ui->screen == (uint8_t)PG_SCREEN_JOURNAL
                       ? (uint8_t)PG_SCREEN_PLANT : (uint8_t)PG_SCREEN_JOURNAL);
        return true;
    }
    if (in->help) {
        ui->help_open = true;
        return true;
    }
    if (in->cancel) {
        if (ui->screen == (uint8_t)PG_SCREEN_CHOOSER &&
            ui->chooser_step != (uint8_t)PG_CHOOSER_SPECIES) {
            ui->chooser_step = (uint8_t)(ui->chooser_step - 1u);
            kilix_ui_focus_init(&ui->chooser,
                                ui->chooser_step ==
                                    (uint8_t)PG_CHOOSER_SPECIES
                                ? (size_t)PG_SPECIES_COUNT
                                : (size_t)PG_POT_COUNT, 4u);
            ui->chooser.selected = ui->chooser_step ==
                                       (uint8_t)PG_CHOOSER_SPECIES
                                   ? ui->chooser_species : ui->chooser_pot;
            return true;
        }
        if (ui->screen == (uint8_t)PG_SCREEN_PLANT) {
            /* Not consumed: the host decides what Esc on the home screen
             * means (the standalone game pauses; an embedder may leave). */
            return false;
        }
        pg_ui_back(ui);
        return true;
    }

    /* ---- the plant screen ---- */
    if (ui->screen == (uint8_t)PG_SCREEN_PLANT) {
        if (in->open_actions) {
            ui->verbs_open = true;
            return true;
        }
        if (in->move_x != 0) {
            int next = (int)ui->tool + in->move_x;
            if (next < 0) next = PG_TOOLBAR_SLOTS - 1;
            if (next >= PG_TOOLBAR_SLOTS) next = 0;
            ui->tool = (uint8_t)next;
            return true;
        }
        if (pointer_valid) {
            ui->hover_tool = (int8_t)pg_ui_toolbar_hit(in->pointer_x,
                                                       in->pointer_y);
        }
        if (in->pointer_pressed && ui->hover_tool >= 0) {
            ui->tool = (uint8_t)ui->hover_tool;
            if (PG_TOOLBAR[ui->tool].verb == PG_NO_VERB) {
                ui->verbs_open = true;
            } else {
                choose_verb(ui, state, PG_TOOLBAR[ui->tool].verb);
            }
            return true;
        }
        if (in->confirm) {
            if (PG_TOOLBAR[ui->tool % PG_TOOLBAR_SLOTS].verb == PG_NO_VERB) {
                ui->verbs_open = true;
            } else {
                choose_verb(ui, state,
                            PG_TOOLBAR[ui->tool % PG_TOOLBAR_SLOTS].verb);
            }
            return true;
        }
        /* The repot and sleeve shortcuts need the same routing as the list:
         * a repot picks its pot first, and the sleeve key toggles. */
        if (in->repot) {
            choose_verb(ui, state, (uint8_t)PG_VERB_REPOT);
            return true;
        }
        if (in->sleeve) {
            choose_verb(ui, state, (uint8_t)PG_VERB_SLEEVE_LIFT);
            return true;
        }
        if (in->toggle_label) {
            request(ui, (uint8_t)PG_VERB_READ_LABEL, 0u);
            return true;
        }
        return false;
    }

    /* ---- the chooser: cards, left to right ---- */
    if (ui->screen == (uint8_t)PG_SCREEN_CHOOSER) {
        int step = in->move_x != 0 ? in->move_x : in->move_y;
        if (ui->chooser_step != (uint8_t)PG_CHOOSER_CONFIRM && step != 0) {
            (void)kilix_ui_focus_apply(&ui->chooser, step < 0
                                       ? KILIX_UI_ACTION_UP
                                       : KILIX_UI_ACTION_DOWN, NULL);
            return true;
        }
        if (ui->chooser_step != (uint8_t)PG_CHOOSER_CONFIRM && pointer_valid) {
            int hit = card_hit(in->pointer_x, in->pointer_y);
            if (hit >= 0 && (size_t)hit < ui->chooser.item_count) {
                if (in->pointer_moved || in->pointer_pressed) {
                    ui->chooser.selected = (size_t)hit;
                }
                if (in->pointer_pressed) {
                    chooser_advance(ui);
                    return true;
                }
            }
        }
        if (in->confirm && ui->chooser_step != (uint8_t)PG_CHOOSER_CONFIRM) {
            chooser_advance(ui);
            return true;
        }
        /* Confirm on the last step is pg_update's: it plants. */
        return false;
    }

    focus = active_focus(ui);
    if (focus == NULL) return false;

    if (in->move_y < 0 || in->menu_delta > 0) {
        (void)kilix_ui_focus_apply(focus, KILIX_UI_ACTION_UP, NULL);
        return true;
    }
    if (in->move_y > 0 || in->menu_delta < 0) {
        (void)kilix_ui_focus_apply(focus, KILIX_UI_ACTION_DOWN, NULL);
        return true;
    }
    if (ui->screen == (uint8_t)PG_SCREEN_CALENDAR && in->move_x != 0) {
        (void)kilix_ui_focus_apply(focus, in->move_x < 0
                                   ? KILIX_UI_ACTION_UP
                                   : KILIX_UI_ACTION_DOWN, NULL);
        return true;
    }
    if ((in->confirm || in->pointer_pressed) &&
        (ui->screen == (uint8_t)PG_SCREEN_AWAY ||
         ui->screen == (uint8_t)PG_SCREEN_JOURNAL ||
         ui->screen == (uint8_t)PG_SCREEN_CALENDAR)) {
        pg_ui_goto(ui, (uint8_t)PG_SCREEN_PLANT);
        return true;
    }
    return false;
}

/* ---- drawing: the plant screen ------------------------------------------ */

static void reading_row(ki_td_soft_renderer *renderer, const ki_td_view *view,
                        const pg_graphics *graphics, float x, float y,
                        float w, uint8_t sheet, uint8_t icon,
                        const char *label, const char *words,
                        float fraction, uint32_t color)
{
    pg_icon(renderer, view, graphics, sheet, icon, x, y - 1.0f, 12.0f, 1.0f);
    pg_text(renderer, view, x + 15.0f, y, label, PG_INK_MUTED, PG_TEXT_SMALL,
            PG_ALIGN_LEFT);
    pg_text(renderer, view, x + w, y, words, color, PG_TEXT_SMALL,
            PG_ALIGN_RIGHT);
    pg_bar(renderer, view, x + 15.0f, y + 9.0f, w - 15.0f, 2.0f, fraction,
           color);
}

static uint32_t tone_color(uint8_t tone)
{
    switch (tone) {
    case PG_TONE_GOOD: return PG_ACCENT;
    case PG_TONE_WARN: return PG_WARN;
    case PG_TONE_BAD:  return PG_DANGER;
    default:           return PG_GOLD;
    }
}

static void draw_nameplate(ki_td_soft_renderer *renderer,
                           const ki_td_view *view, const pg_state *state)
{
    static const char *const STAGES[PG_STAGE_COUNT] = {
        "Establishing", "Growing", "Mature", "Specimen"
    };
    const pg_plant *plant = &state->plants[0];
    const pg_species *species = pg_content_species(plant->species_id);
    const pg_spot *spot = pg_content_spot(plant->spot_id);
    char line1[64];
    char line2[80];
    uint32_t day = pg_sim_care_day(state, state->anchor.last_wall_s) + 1u;
    float width;

    (void)snprintf(line1, sizeof line1, "%s",
                   plant->name[0] != '\0' ? plant->name
                   : (species != NULL ? species->default_plant_name : "Plant"));
    (void)snprintf(line2, sizeof line2, "%s  -  day %u  -  %s",
                   species != NULL ? species->common_name : "",
                   (unsigned)day,
                   STAGES[plant->growth_stage < PG_STAGE_COUNT
                          ? plant->growth_stage : 0u]);
    width = pg_text_width(view, PG_TEXT_SMALL, line2);
    if (pg_text_width(view, PG_TEXT_BODY, line1) > width) {
        width = pg_text_width(view, PG_TEXT_BODY, line1);
    }
    pg_panel(renderer, view, 6.0f, 6.0f, width + 14.0f, 34.0f, 1.0f);
    pg_text(renderer, view, 13.0f, 9.0f, line1, PG_INK, PG_TEXT_BODY,
            PG_ALIGN_LEFT);
    pg_text(renderer, view, 13.0f, 27.0f, line2, PG_INK_MUTED, PG_TEXT_SMALL,
            PG_ALIGN_LEFT);
    if (spot != NULL) {
        (void)spot;
    }
}

static void draw_clipboard(ki_td_soft_renderer *renderer,
                           const ki_td_view *view, const pg_state *state,
                           const pg_graphics *graphics)
{
    const pg_plant *plant = &state->plants[0];
    pg_care_env env = pg_sim_env_now(state, 0u);
    uint16_t moisture = pg_care_moisture_whole_l(plant);
    uint8_t health = pg_plant_health(plant);
    float x = (float)PG_PANEL_X;
    float w = (float)PG_UI_PANEL_W;
    float y = (float)PG_UI_PANEL_Y;
    float inner = w - 16.0f;
    float health_fraction = (float)(PG_HEALTH_DEAD - (health < PG_HEALTH_COUNT
                                                      ? health : 5u)) / 5.0f;
    float notes_y;
    float notes_h;
    int index;

    pg_panel(renderer, view, x, y, w, 84.0f, 1.0f);
    reading_row(renderer, view, graphics, x + 8.0f, y + 7.0f, inner,
                (uint8_t)PG_SHEET_ICONS, (uint8_t)PG_ICON_LEAF, "Health",
                pg_ui_health_words(health), health_fraction,
                pg_health_color(health));
    reading_row(renderer, view, graphics, x + 8.0f, y + 22.0f, inner,
                (uint8_t)PG_SHEET_ICONS, (uint8_t)PG_ICON_DROP, "Soil",
                pg_ui_moisture_words(moisture),
                (float)moisture / (float)PG_LEVEL_MAX, PG_WATER);
    reading_row(renderer, view, graphics, x + 8.0f, y + 37.0f, inner,
                (uint8_t)PG_SHEET_ICONS,
                env.is_daylight ? (uint8_t)PG_ICON_SUN : (uint8_t)PG_ICON_MOON,
                "Light", pg_ui_light_words(env.light_band, env.dli_day_c),
                (float)env.dli_day_c / 1800.0f, PG_GOLD);
    reading_row(renderer, view, graphics, x + 8.0f, y + 52.0f, inner,
                (uint8_t)PG_SHEET_ICONS, (uint8_t)PG_ICON_THERMOMETER, "Air",
                pg_ui_humidity_words(env.rh_pct), (float)env.rh_pct / 100.0f,
                UINT32_C(0xa9c7c0));
    reading_row(renderer, view, graphics, x + 8.0f, y + 67.0f, inner,
                (uint8_t)PG_SHEET_ICONS, (uint8_t)PG_ICON_SEEDLING, "Food",
                food_words(plant->nutrition),
                (float)plant->nutrition / (float)PG_LEVEL_MAX,
                UINT32_C(0xc9a46a));

    /* The notebook. */
    notes_y = y + 90.0f;
    notes_h = (float)PG_TB_Y - 6.0f - notes_y;
    pg_panel(renderer, view, x, notes_y, w, notes_h, 1.0f);
    pg_icon(renderer, view, graphics, (uint8_t)PG_SHEET_ICONS,
            (uint8_t)PG_ICON_NOTEBOOK, x + 7.0f, notes_y + 4.0f, 12.0f, 1.0f);
    pg_text(renderer, view, x + 22.0f, notes_y + 6.0f, "NOTEBOOK",
            PG_INK_DIM, PG_TEXT_SMALL, PG_ALIGN_LEFT);
    {
        float cursor = notes_y + 20.0f;
        float bottom = notes_y + notes_h - 4.0f;
        float line_h = pg_text_line_height(view, PG_TEXT_SMALL);
        int shown = 0;

        if (state->fx.note_count == 0u) {
            pg_care_env env_now = pg_sim_env_now(state, 0u);
            const pg_advice *tip = pg_advice_current(
                plant, &env_now, state->clock.care_seconds_total);
            const char *text = tip != NULL && tip->body != NULL
                ? tip->body
                : "Nothing to report. Press C to check the soil before you "
                  "water: the soil decides, not the calendar.";
            pg_text(renderer, view, x + 8.0f, cursor,
                    tip != NULL && tip->title != NULL ? tip->title : "All quiet",
                    tip != NULL ? PG_WARN : PG_ACCENT, PG_TEXT_SMALL,
                    PG_ALIGN_LEFT);
            (void)pg_text_wrapped(renderer, view, x + 8.0f, cursor + line_h + 1.0f,
                                  inner, text, PG_INK, PG_TEXT_SMALL,
                                  (int)((bottom - cursor - line_h) / line_h));
        }
        for (index = 0; index < (int)state->fx.note_count; ++index) {
            const pg_note *note = &state->fx.notes[index];
            int lines = pg_text_wrap_count(view, inner, note->text,
                                           PG_TEXT_SMALL);
            float need = line_h * (float)(lines + 1) + 4.0f;
            uint32_t ink = index == 0 ? PG_INK : PG_INK_DIM;
            int allowed;
            if (cursor + line_h * 2.0f > bottom) break;
            allowed = (int)((bottom - cursor) / line_h) - 1;
            if (allowed < 1) break;
            pg_text(renderer, view, x + 8.0f, cursor, note->title,
                    index == 0 ? tone_color(note->tone)
                               : pg_mix(tone_color(note->tone), PG_PANEL, 0.4f),
                    PG_TEXT_SMALL, PG_ALIGN_LEFT);
            (void)pg_text_wrapped(renderer, view, x + 8.0f, cursor + line_h + 1.0f,
                                  inner, note->text, ink, PG_TEXT_SMALL,
                                  allowed);
            cursor += need;
            shown += 1;
        }
        (void)shown;
    }
}

static void draw_toolbar(ki_td_soft_renderer *renderer,
                         const ki_td_view *view, const pg_state *state,
                         const pg_ui_state *ui, const pg_graphics *graphics)
{
    int slot;
    const pg_tool_slot *focused = &PG_TOOLBAR[ui->tool % PG_TOOLBAR_SLOTS];
    float hint_x = (float)(PG_TB_X0 + PG_TOOLBAR_SLOTS * PG_TB_SLOT + 6);
    char hint[96];
    const char *reason = NULL;
    pg_legality legality = PG_LEGAL_ALLOWED;

    pg_panel(renderer, view, 4.0f, (float)PG_TB_Y - 3.0f,
             (float)PG_LOGICAL_WIDTH - 8.0f, (float)PG_TB_H + 5.0f, 1.0f);
    for (slot = 0; slot < PG_TOOLBAR_SLOTS; ++slot) {
        float bx = (float)(PG_TB_X0 + slot * PG_TB_SLOT);
        float by = (float)PG_TB_Y;
        int face = 0;
        if (slot == (int)ui->tool) face = 1;
        if (slot == (int)ui->hover_tool) face = face == 1 ? 1 : 1;
        if (slot == (int)ui->tool && state->fx.action_t < 0.15f) face = 2;
        pg_button(renderer, view, bx, by, (float)PG_TB_BUTTON,
                  (float)PG_TB_BUTTON, face);
        pg_icon(renderer, view, graphics, (uint8_t)PG_SHEET_TOOLS,
                PG_TOOLBAR[slot].icon, bx + 2.0f, by + 1.0f,
                (float)PG_TB_BUTTON - 4.0f, 1.0f);
        if (PG_TOOLBAR[slot].verb != PG_NO_VERB) {
            pg_text(renderer, view, bx + (float)PG_TB_BUTTON - 1.0f,
                    by + (float)PG_TB_BUTTON - 8.0f, PG_TOOLBAR[slot].key,
                    slot == (int)ui->tool ? PG_INK : PG_INK_MUTED,
                    PG_TEXT_SMALL, PG_ALIGN_RIGHT);
        }
    }
    if (focused->verb != PG_NO_VERB) {
        legality = pg_actions_legality(state, 0u, (pg_verb)focused->verb,
                                       &reason);
    }
    (void)snprintf(hint, sizeof hint, "%s", focused->label);
    pg_text(renderer, view, hint_x, (float)PG_TB_Y + 2.0f, hint,
            legality == PG_LEGAL_ALLOWED ? PG_INK
            : (legality == PG_LEGAL_WARNED ? PG_WARN : PG_DANGER),
            PG_TEXT_SMALL, PG_ALIGN_LEFT);
    (void)snprintf(hint, sizeof hint, "%s  Enter: use   Tab: all   H: help",
                   focused->verb != PG_NO_VERB ? "<- ->" : "<- ->");
    pg_text(renderer, view, hint_x, (float)PG_TB_Y + 12.0f, hint, PG_INK_DIM,
            PG_TEXT_SMALL, PG_ALIGN_LEFT);
}

static void draw_verb_list(ki_td_soft_renderer *renderer,
                           const ki_td_view *view, const pg_state *state,
                           const pg_ui_state *ui, const pg_graphics *graphics)
{
    size_t row;
    size_t selected = ui->actions.selected % (size_t)PG_VERB_COUNT;
    uint8_t verb = PG_VERB_ORDER[selected];
    const char *reason = NULL;
    pg_legality legality;
    float detail_x = (float)(PG_VL_X + PG_VL_LIST_W + 16);
    float detail_w = (float)(PG_VL_X + PG_VL_W) - detail_x - 10.0f;
    char title[48];
    float y;

    pg_wash(renderer, view, PG_INK_SHADOW, 0.45f);
    pg_panel(renderer, view, (float)PG_VL_X, (float)PG_VL_Y, (float)PG_VL_W,
             (float)PG_VL_H, 1.0f);
    pg_text(renderer, view, (float)PG_VL_X + 10.0f, (float)PG_VL_Y + 6.0f,
            "Everything you can do", PG_GOLD, PG_TEXT_SMALL, PG_ALIGN_LEFT);
    for (row = 0u; row < ui->actions.page_size; ++row) {
        size_t index = ui->actions.first_visible + row;
        uint8_t v;
        pg_legality l;
        float ry = (float)(PG_VL_Y + 22) + (float)row * (float)PG_VL_ROW;
        if (index >= (size_t)PG_VERB_COUNT) break;
        v = PG_VERB_ORDER[index];
        l = pg_actions_legality(state, 0u, (pg_verb)v, NULL);
        if (index == selected) {
            pg_well(renderer, view, (float)PG_VL_X + 6.0f, ry - 1.0f,
                    (float)PG_VL_LIST_W, (float)PG_VL_ROW - 1.0f,
                    PG_ACCENT_DEEP, 0.85f);
        }
        pg_icon(renderer, view, graphics, (uint8_t)PG_SHEET_TOOLS,
                pg_feedback_verb_tool((pg_verb)v), (float)PG_VL_X + 8.0f, ry,
                13.0f, 1.0f);
        pg_feedback_verb_title((pg_verb)v, title, sizeof title);
        pg_text(renderer, view, (float)PG_VL_X + 25.0f, ry + 3.0f, title,
                l == PG_LEGAL_ALLOWED ? PG_INK
                : (l == PG_LEGAL_WARNED ? PG_WARN : PG_DANGER),
                PG_TEXT_SMALL, PG_ALIGN_LEFT);
    }
    /* Scroll hints. */
    if (ui->actions.first_visible > 0u) {
        pg_text(renderer, view, (float)(PG_VL_X + PG_VL_LIST_W),
                (float)PG_VL_Y + 12.0f, "^", PG_INK_MUTED, PG_TEXT_SMALL,
                PG_ALIGN_RIGHT);
    }
    if (ui->actions.first_visible + ui->actions.page_size <
        (size_t)PG_VERB_COUNT) {
        pg_text(renderer, view, (float)(PG_VL_X + PG_VL_LIST_W),
                (float)(PG_VL_Y + PG_VL_H) - 12.0f, "v", PG_INK_MUTED,
                PG_TEXT_SMALL, PG_ALIGN_RIGHT);
    }

    /* The detail pane. */
    legality = pg_actions_legality(state, 0u, (pg_verb)verb, &reason);
    pg_icon(renderer, view, graphics, (uint8_t)PG_SHEET_TOOLS,
            pg_feedback_verb_tool((pg_verb)verb), detail_x, (float)PG_VL_Y + 22.0f,
            40.0f, 1.0f);
    pg_feedback_verb_title((pg_verb)verb, title, sizeof title);
    pg_text_wrapped(renderer, view, detail_x + 46.0f, (float)PG_VL_Y + 30.0f,
                    detail_w - 46.0f, title, PG_INK, PG_TEXT_SMALL, 3);
    y = (float)PG_VL_Y + 70.0f;
    y += (float)pg_text_wrapped(renderer, view, detail_x, y, detail_w,
                                pg_feedback_verb_blurb((pg_verb)verb),
                                PG_INK_MUTED, PG_TEXT_SMALL, 6) *
         pg_text_line_height(view, PG_TEXT_SMALL) + 8.0f;
    if (legality != PG_LEGAL_ALLOWED && reason != NULL) {
        pg_text(renderer, view, detail_x, y,
                legality == PG_LEGAL_REFUSED ? "Not now:" : "Careful:",
                legality == PG_LEGAL_REFUSED ? PG_DANGER : PG_WARN,
                PG_TEXT_SMALL, PG_ALIGN_LEFT);
        (void)pg_text_wrapped(renderer, view, detail_x,
                              y + pg_text_line_height(view, PG_TEXT_SMALL) + 2.0f,
                              detail_w, reason, PG_INK, PG_TEXT_SMALL, 7);
    }
    pg_text(renderer, view, (float)(PG_VL_X + PG_VL_W) - 10.0f,
            (float)(PG_VL_Y + PG_VL_H) - 12.0f,
            "Enter: do it   Esc: close", PG_INK_DIM, PG_TEXT_SMALL,
            PG_ALIGN_RIGHT);
}

static void draw_picker(ki_td_soft_renderer *renderer, const ki_td_view *view,
                        const pg_ui_state *ui)
{
    size_t index;
    size_t count = picker_count(ui->picker_verb);
    float h = 34.0f + (float)count * 16.0f;
    const char *heading = ui->picker_verb == (uint8_t)PG_VERB_MOVE
        ? "Move it where?"
        : (ui->picker_verb == (uint8_t)PG_VERB_WATER_SOURCE
           ? "Which water?" : "Into which pot?");

    pg_wash(renderer, view, PG_INK_SHADOW, 0.35f);
    pg_panel(renderer, view, 142.0f, 72.0f, 196.0f, h, 1.0f);
    pg_text(renderer, view, 152.0f, 80.0f, heading, PG_GOLD, PG_TEXT_SMALL,
            PG_ALIGN_LEFT);
    for (index = 0u; index < count; ++index) {
        float ry = 96.0f + (float)index * 16.0f;
        if (index == ui->picker.selected) {
            pg_well(renderer, view, 148.0f, ry - 2.0f, 184.0f, 15.0f,
                    PG_ACCENT_DEEP, 0.85f);
        }
        pg_text(renderer, view, 156.0f, ry + 2.0f,
                picker_label(ui->picker_verb, index),
                index == ui->picker.selected ? PG_INK : PG_INK_MUTED,
                PG_TEXT_SMALL, PG_ALIGN_LEFT);
    }
}

void pg_ui_draw_help_card(ki_td_soft_renderer *renderer, const ki_td_view *view)
{
    static const char *const KEYS[][2] = {
        { "C", "check the soil" },       { "L", "lift the pot" },
        { "W", "water thoroughly" },     { "F", "feed, half strength" },
        { "M", "mist" },                 { "R", "rotate a quarter turn" },
        { "P", "wipe the leaves" },      { "T", "trim damaged tissue" },
        { "O", "repot (choose a pot)" }, { "D", "empty the saucer" },
        { "S", "the cachepot sleeve" },  { "B", "read the label" },
        { "K", "calendar" },             { "J", "journal" },
        { "Tab", "every other action" }, { "<- ->", "choose a tool" },
        { "Enter", "use it" },           { "Esc", "back / pause" },
        { "Mouse", "click tools, cards" },{ "Q", "quit (from the menu)" }
    };
    size_t index;
    float x0 = 40.0f;
    float y0 = 22.0f;

    pg_wash(renderer, view, PG_INK_SHADOW, 0.5f);
    pg_panel(renderer, view, x0, y0, 400.0f, 222.0f, 1.0f);
    pg_text(renderer, view, 240.0f, y0 + 8.0f, "How to look after it", PG_GOLD,
            PG_TEXT_BODY, PG_ALIGN_CENTER);
    for (index = 0u; index < sizeof KEYS / sizeof KEYS[0]; ++index) {
        float col = (index % 2u) == 0u ? x0 + 14.0f : x0 + 206.0f;
        float row = y0 + 32.0f + (float)(index / 2u) * 12.0f;
        pg_text(renderer, view, col + 34.0f, row, KEYS[index][0], PG_GOLD,
                PG_TEXT_SMALL, PG_ALIGN_RIGHT);
        pg_text(renderer, view, col + 40.0f, row, KEYS[index][1], PG_INK,
                PG_TEXT_SMALL, PG_ALIGN_LEFT);
    }
    (void)pg_text_wrapped(renderer, view, x0 + 14.0f, y0 + 160.0f, 372.0f,
                          "The plant lives on the real clock: it dries, "
                          "grows and rests while the game is closed. Water "
                          "when the soil says so, not on a schedule. Light "
                          "and warmth set how fast it drinks; the pot sets "
                          "how long the water stays.",
                          PG_INK_MUTED, PG_TEXT_SMALL, 5);
    pg_text(renderer, view, 240.0f, y0 + 208.0f, "Any key to close",
            PG_INK_DIM, PG_TEXT_SMALL, PG_ALIGN_CENTER);
}

static void draw_plant_screen(ki_td_soft_renderer *renderer,
                              const ki_td_view *view, const pg_state *state,
                              const pg_ui_state *ui,
                              const pg_graphics *graphics)
{
    draw_nameplate(renderer, view, state);
    draw_clipboard(renderer, view, state, graphics);
    draw_toolbar(renderer, view, state, ui, graphics);
    if (ui->verbs_open) {
        draw_verb_list(renderer, view, state, ui, graphics);
    }
    if (ui->picker_open) {
        draw_picker(renderer, view, ui);
    }
}

/* ---- the chooser --------------------------------------------------------- */

static const char *const SPECIES_BLURB[PG_SPECIES_COUNT] = {
    "Trails happily and forgives a missed watering. Droops to tell you it "
    "is thirsty.",
    ("Thrives on being left alone. Too much water is the one reliable way "
     "to lose it."),
    ("Collapses dramatically when dry and stands back up within hours. "
     "May flower."),
    "Folds its leaves up at night. Wants steady moisture and soft water."
};

static const char *const POT_BLURB[PG_POT_COUNT] = {
    ("Unglazed clay breathes through its walls. Dries fast; forgives a "
     "heavy hand."),
    "Glazed ceramic holds water longer. Steady, and easy to overdo.",
    "Light plastic. Lift it and you know at once how wet it is.",
    "No hole at all. Pretty, and it keeps every drop you give it."
};

static void draw_difficulty(ki_td_soft_renderer *renderer,
                            const ki_td_view *view, float x, float y,
                            uint8_t difficulty)
{
    uint8_t dot;
    for (dot = 1u; dot <= 5u; ++dot) {
        ki_td_soft_fill_circle(renderer, view, x + (float)dot * 6.0f, y, 2.0f,
                               dot <= difficulty ? PG_GOLD : PG_PANEL_RIM_LO,
                               1.0f);
    }
}

static void draw_chooser_screen(ki_td_soft_renderer *renderer,
                                const ki_td_view *view,
                                const pg_ui_state *ui,
                                const pg_graphics *graphics,
                                const pg_fx *fx)
{
    size_t index;
    const char *heading;
    float bob = fx != NULL && !fx->reduce_motion
              ? 1.5f * sinf((float)fx->time * 3.0f) : 0.0f;

    pg_wash(renderer, view, PG_INK_SHADOW, 0.35f);
    if (ui->chooser_step == (uint8_t)PG_CHOOSER_CONFIRM) {
        const pg_species *species = pg_content_species(ui->chooser_species);
        const pg_pot *pot = pg_content_pot(ui->chooser_pot);
        char line[96];
        pg_panel(renderer, view, 90.0f, 40.0f, 300.0f, 186.0f, 1.0f);
        pg_text(renderer, view, 240.0f, 48.0f, "Ready to plant", PG_GOLD,
                PG_TEXT_BODY, PG_ALIGN_CENTER);
        if (!pg_species_sprite(renderer, view, graphics, ui->chooser_species,
                               1u, 0u, 110.0f, 66.0f, 90.0f, 90.0f)) {
            pg_icon(renderer, view, graphics, (uint8_t)PG_SHEET_ICONS,
                    (uint8_t)PG_ICON_SEEDLING, 130.0f, 90.0f, 48.0f, 1.0f);
        }
        (void)pg_pot_sprite(renderer, view, graphics, ui->chooser_pot,
                            120.0f, 150.0f, 70.0f, 40.0f);
        (void)snprintf(line, sizeof line, "%s",
                       species != NULL ? species->common_name : "");
        pg_text(renderer, view, 214.0f, 80.0f, line, PG_INK, PG_TEXT_SMALL,
                PG_ALIGN_LEFT);
        (void)snprintf(line, sizeof line, "in the %s",
                       pot != NULL ? pot->display_name : "pot");
        pg_text(renderer, view, 214.0f, 92.0f, line, PG_INK_MUTED,
                PG_TEXT_SMALL, PG_ALIGN_LEFT);
        (void)pg_text_wrapped(renderer, view, 214.0f, 110.0f, 166.0f,
                              POT_BLURB[ui->chooser_pot % PG_POT_COUNT],
                              PG_INK, PG_TEXT_SMALL, 6);
        pg_text(renderer, view, 240.0f, 204.0f,
                "Enter: plant it    Esc: go back", PG_ACCENT, PG_TEXT_SMALL,
                PG_ALIGN_CENTER);
        return;
    }
    heading = ui->chooser_step == (uint8_t)PG_CHOOSER_SPECIES
            ? "Choose a plant" : "And a pot for it";
    pg_text(renderer, view, 240.0f, 12.0f, heading, PG_INK, PG_TEXT_BODY,
            PG_ALIGN_CENTER);
    for (index = 0u; index < 4u; ++index) {
        float x = (float)card_x(index);
        float y = (float)PG_CARD_Y;
        bool focused = ui->chooser.selected == index;
        float lift = focused ? -3.0f + bob : 0.0f;
        const char *name;
        const char *blurb;

        pg_panel(renderer, view, x, y + lift, (float)PG_CARD_W,
                 (float)PG_CARD_H, 1.0f);
        if (focused) {
            pg_well(renderer, view, x + 3.0f, y + lift + 3.0f,
                    (float)PG_CARD_W - 6.0f, 2.0f, PG_ACCENT, 1.0f);
        }
        if (ui->chooser_step == (uint8_t)PG_CHOOSER_SPECIES) {
            const pg_species *species = pg_content_species((uint8_t)index);
            name = species != NULL ? species->common_name : "";
            blurb = SPECIES_BLURB[index];
            if (!pg_species_sprite(renderer, view, graphics, (uint8_t)index,
                                   2u, 0u, x + 8.0f, y + lift + 8.0f,
                                   (float)PG_CARD_W - 16.0f, 74.0f)) {
                pg_icon(renderer, view, graphics, (uint8_t)PG_SHEET_ICONS,
                        (uint8_t)PG_ICON_SEEDLING, x + 33.0f, y + lift + 30.0f,
                        40.0f, 1.0f);
            }
            draw_difficulty(renderer, view, x + 30.0f, y + lift + 102.0f,
                            species != NULL ? species->difficulty : 1u);
        } else {
            const pg_pot *pot = pg_content_pot((uint8_t)index);
            name = pot != NULL ? pot->display_name : "";
            blurb = POT_BLURB[index];
            if (!pg_pot_sprite(renderer, view, graphics, (uint8_t)index,
                               x + 10.0f, y + lift + 26.0f,
                               (float)PG_CARD_W - 20.0f, 56.0f)) {
                pg_icon(renderer, view, graphics, (uint8_t)PG_SHEET_TOOLS,
                        (uint8_t)PG_TOOL_POT, x + 29.0f, y + lift + 30.0f,
                        48.0f, 1.0f);
            }
        }
        (void)pg_text_wrapped(renderer, view, x + 7.0f, y + lift + 86.0f,
                              (float)PG_CARD_W - 12.0f, name,
                              focused ? PG_GOLD : PG_INK, PG_TEXT_SMALL, 2);
        (void)pg_text_wrapped(renderer, view, x + 7.0f, y + lift + 110.0f,
                              (float)PG_CARD_W - 12.0f, blurb,
                              focused ? PG_INK : PG_INK_MUTED, PG_TEXT_SMALL,
                              7);
    }
    pg_text(renderer, view, 240.0f, 222.0f,
            ui->chooser_step == (uint8_t)PG_CHOOSER_SPECIES
            ? "<- -> choose    Enter: pick    Difficulty is the row of dots"
            : "<- -> choose    Enter: pick    Esc: back to the plants",
            PG_INK_MUTED, PG_TEXT_SMALL, PG_ALIGN_CENTER);
}

/* ---- journal and the away report ----------------------------------------
 *
 * The same list twice, because they are the same thing: what happened while
 * you were not looking. The away report is the journal filtered to the last
 * absence, and calling it a second screen would have meant a second layout to
 * keep in agreement with the first. */
static void draw_journal_screen(ki_td_soft_renderer *renderer,
                                const ki_td_view *view,
                                const pg_state *state,
                                const pg_ui_state *ui,
                                const pg_graphics *graphics)
{
    static const char *const KIND_TEXT[PG_JOURNAL_KIND_COUNT] = {
        "", "It got thirsty", "It collapsed", "It perked up",
        "The soil stayed wet", "The roots suffered", "The soak finished",
        "The flush finished", "A new leaf", "It grew", "A spathe opened",
        "The rain jug filled", "A day went by", "It went dormant",
        "It woke up", "It started ailing", "It is in real trouble",
        "It died", "Left alone", "The clock was unsettled", "Watered", "Fed",
        "Repotted", "Moved"
    };
    pg_journal_entry entries[PG_JOURNAL_REPORT_MAX];
    float x0 = 40.0f;
    float y0 = 14.0f;
    float w = (float)PG_LOGICAL_WIDTH - 80.0f;
    float h = (float)PG_LOGICAL_HEIGHT - 28.0f;
    size_t count;
    size_t row;
    size_t page = 12u;
    size_t first;

    count = pg_journal_recent(state, entries, PG_JOURNAL_REPORT_MAX);
    pg_wash(renderer, view, PG_INK_SHADOW, 0.35f);
    pg_panel(renderer, view, x0, y0, w, h, 1.0f);
    pg_icon(renderer, view, graphics, (uint8_t)PG_SHEET_ICONS,
            (uint8_t)PG_ICON_NOTEBOOK, x0 + 10.0f, y0 + 6.0f, 18.0f, 1.0f);
    pg_text(renderer, view, x0 + 34.0f, y0 + 8.0f,
            "Journal", PG_GOLD, PG_TEXT_BODY, PG_ALIGN_LEFT);
    pg_text(renderer, view, x0 + w - 10.0f, y0 + 13.0f,
            "what happened while you were not looking", PG_INK_DIM,
            PG_TEXT_SMALL, PG_ALIGN_RIGHT);
    if (count == 0u) {
        pg_text(renderer, view, x0 + 14.0f, y0 + 40.0f,
                "Nothing has happened yet.", PG_INK_MUTED, PG_TEXT_SMALL,
                PG_ALIGN_LEFT);
    } else {
        /* Newest first: the end of the ring is the latest. */
        first = ui->journal.selected < count ? ui->journal.selected : 0u;
        if (first + page > count) first = count > page ? count - page : 0u;
        for (row = 0u; row < page && first + row < count; ++row) {
            const pg_journal_entry *entry = &entries[count - 1u - (first + row)];
            char when[32];
            float ry = y0 + 34.0f + (float)row * 15.0f;
            const char *what = entry->kind < PG_JOURNAL_KIND_COUNT
                             ? KIND_TEXT[entry->kind] : "";
            uint32_t ink = PG_INK;
            if (entry->kind == PG_JOURNAL_DIED ||
                entry->kind == PG_JOURNAL_TERMINAL ||
                entry->kind == PG_JOURNAL_ROOTS_SUFFERED) ink = PG_DANGER;
            else if (entry->kind == PG_JOURNAL_THIRSTY ||
                     entry->kind == PG_JOURNAL_COLLAPSED ||
                     entry->kind == PG_JOURNAL_AILING ||
                     entry->kind == PG_JOURNAL_SOIL_STAYED_WET) ink = PG_WARN;
            else if (entry->kind == PG_JOURNAL_NEW_LEAF ||
                     entry->kind == PG_JOURNAL_GREW ||
                     entry->kind == PG_JOURNAL_SPATHE ||
                     entry->kind == PG_JOURNAL_PERKED_UP) ink = PG_ACCENT;
            if ((row & 1u) == 0u) {
                pg_well(renderer, view, x0 + 8.0f, ry - 3.0f, w - 16.0f, 14.0f,
                        PG_PANEL_HI, 0.35f);
            }
            if (pg_journal_detail_is_hour(entry->kind)) {
                (void)snprintf(when, sizeof when, "Day %u, %02u:00",
                               (unsigned)entry->care_day + 1u,
                               (unsigned)(entry->detail % 24u));
            } else {
                (void)snprintf(when, sizeof when, "Day %u",
                               (unsigned)entry->care_day + 1u);
            }
            pg_text(renderer, view, x0 + 14.0f, ry, when, PG_INK_MUTED,
                    PG_TEXT_SMALL, PG_ALIGN_LEFT);
            pg_text(renderer, view, x0 + 100.0f, ry, what, ink, PG_TEXT_SMALL,
                    PG_ALIGN_LEFT);
        }
    }
    pg_text(renderer, view, x0 + w - 10.0f, y0 + h - 12.0f,
            "Up/Down: scroll   Enter or Esc: back to the plant", PG_INK_DIM,
            PG_TEXT_SMALL, PG_ALIGN_RIGHT);
}

/* ---- the two screens that need a decision ------------------------------- */
static void draw_modal_screen(ki_td_soft_renderer *renderer,
                              const ki_td_view *view, const pg_ui_state *ui,
                              const pg_graphics *graphics)
{
    const char *heading;
    const char *body;

    if (ui->screen == (uint8_t)PG_SCREEN_DAMAGED) {
        heading = "The notebook is smudged";
        body = "Both copies of this plant's record are unreadable. Nothing "
               "has been erased. Press Enter to start a new plant only when "
               "you are ready.";
    } else {
        heading = "It did not make it";
        body = "That happens, and it is usually the soil rather than you. "
               "The pot and the calendar are still here. Press Enter to "
               "choose a new plant.";
    }
    pg_wash(renderer, view, PG_INK_SHADOW, 0.45f);
    pg_panel(renderer, view, 80.0f, 76.0f, 320.0f, 112.0f, 1.0f);
    pg_icon(renderer, view, graphics, (uint8_t)PG_SHEET_ICONS,
            (uint8_t)PG_ICON_NOTEBOOK, 92.0f, 86.0f, 20.0f, 1.0f);
    pg_text(renderer, view, 118.0f, 90.0f, heading, PG_GOLD, PG_TEXT_BODY,
            PG_ALIGN_LEFT);
    (void)pg_text_wrapped(renderer, view, 94.0f, 116.0f, 292.0f, body, PG_INK,
                          PG_TEXT_SMALL, 6);
    pg_text(renderer, view, 386.0f, 174.0f, "Enter", PG_ACCENT, PG_TEXT_SMALL,
            PG_ALIGN_RIGHT);
}

/* ---- the calendar screen ------------------------------------------------
 *
 * The month grid on kilix_ui_draw_calendar, wearing this game's palette. All
 * the date arithmetic is here, because the widget deliberately does none. */
static void draw_calendar_screen(ki_td_soft_renderer *renderer,
                                 const ki_td_view *view,
                                 const pg_state *state,
                                 const pg_ui_state *ui,
                                 const kilix_ui_style *style)
{
    static const char *const WEEKDAYS[7] = {"M", "T", "W", "T", "F", "S", "S"};
    static const char *const MONTHS[13] = {
        "", "JANUARY", "FEBRUARY", "MARCH", "APRIL", "MAY", "JUNE", "JULY",
        "AUGUST", "SEPTEMBER", "OCTOBER", "NOVEMBER", "DECEMBER"
    };
    kilix_ui_calendar_day days[42];
    kilix_ui_calendar calendar;
    ki_td_rect rect = {24, 12, PG_LOGICAL_WIDTH - 48, PG_LOGICAL_HEIGHT - 40};
    char title[48];
    pg_date today;
    size_t index;
    int lead;
    int month_days;
    int day;

    if (!pg_calendar_local(state->anchor.last_wall_s,
                           state->anchor.tz_offset_minutes, &today)) {
        return;
    }
    lead = ((int)today.weekday - ((int)today.day - 1) % 7 + 14) % 7;
    {
        static const uint8_t LENGTHS[13] = {0, 31, 28, 31, 30, 31, 30, 31, 31,
                                            30, 31, 30, 31};
        bool leap = (today.year % 4 == 0 && today.year % 100 != 0) ||
                    today.year % 400 == 0;
        month_days = (int)LENGTHS[today.month];
        if (today.month == 2u && leap) month_days = 29;
    }

    memset(days, 0, sizeof days);
    memset(&calendar, 0, sizeof calendar);
    for (index = 0u; index < 42u; ++index) {
        day = (int)index - lead + 1;
        days[index].in_month = day >= 1 && day <= month_days;
        days[index].enabled = days[index].in_month;
        days[index].marks = 0u;
    }
    for (index = 0u; index < (size_t)state->journal_count &&
                     index < (size_t)PG_JOURNAL_RING; ++index) {
        const pg_journal_entry *entry = &state->journal[index];
        int cell;
        uint8_t bit;
        switch ((pg_journal_kind)entry->kind) {
        case PG_JOURNAL_WATERED:   bit = 0x01u; break;
        case PG_JOURNAL_FED:       bit = 0x02u; break;
        case PG_JOURNAL_REPOTTED:  bit = 0x04u; break;
        case PG_JOURNAL_NEW_LEAF:
        case PG_JOURNAL_GREW:      bit = 0x08u; break;
        default:                   bit = 0x10u; break;
        }
        cell = lead + (int)(entry->care_day % (uint32_t)month_days);
        if (cell >= 0 && cell < 42) days[cell].marks |= bit;
    }

    (void)snprintf(title, sizeof title, "%s %d",
                   MONTHS[today.month <= 12u ? today.month : 0u],
                   (int)today.year);
    calendar.title = title;
    calendar.weekday_labels = WEEKDAYS;
    calendar.days = days;
    calendar.day_count = 42u;
    calendar.today = (size_t)(lead + (int)today.day - 1);
    calendar.mark_colors[0] = PG_WATER;
    calendar.mark_colors[1] = PG_GOLD;
    calendar.mark_colors[2] = UINT32_C(0xc98a5a);
    calendar.mark_colors[3] = PG_ACCENT;
    calendar.mark_colors[4] = PG_INK_DIM;
    calendar.font = SR_FONT_COMPACT_7X14;

    pg_wash(renderer, view, PG_INK_SHADOW, 0.35f);
    pg_panel(renderer, view, (float)rect.x - 4.0f, (float)rect.y - 4.0f,
             (float)rect.width + 8.0f, (float)rect.height + 24.0f, 1.0f);
    kilix_ui_draw_calendar(renderer, view, rect, style, NULL, &ui->calendar,
                           &calendar);
    {
        static const struct { uint32_t color; const char *label; } KEY[] = {
            { PG_WATER, "watered" }, { PG_GOLD, "fed" },
            { UINT32_C(0xc98a5a), "repotted" }, { PG_ACCENT, "grew" },
            { PG_INK_DIM, "other" }
        };
        size_t k;
        float kx = (float)rect.x + 6.0f;
        float ky = (float)(rect.y + rect.height) + 6.0f;
        for (k = 0u; k < sizeof KEY / sizeof KEY[0]; ++k) {
            ki_td_soft_fill_circle(renderer, view, kx + 2.0f, ky + 4.0f, 2.0f,
                                   KEY[k].color, 1.0f);
            pg_text(renderer, view, kx + 7.0f, ky, KEY[k].label, PG_INK_MUTED,
                    PG_TEXT_SMALL, PG_ALIGN_LEFT);
            kx += 60.0f;
        }
        pg_text(renderer, view, (float)(rect.x + rect.width) - 6.0f, ky,
                "K or Esc: back", PG_INK_DIM, PG_TEXT_SMALL, PG_ALIGN_RIGHT);
    }
}

void pg_ui_draw(ki_td_soft_renderer *renderer, const ki_td_view *view,
                const pg_state *state, const pg_ui_state *ui,
                const pg_graphics *graphics)
{
    kilix_ui_style style;

    if (renderer == NULL || view == NULL || state == NULL || ui == NULL) {
        return;
    }
    kilix_ui_style_init(&style);
    style.panel_color = PG_PANEL;
    style.border_color = PG_PANEL_RIM;
    style.text_color = PG_INK;
    style.muted_color = PG_INK_DIM;
    style.accent_color = PG_GOLD;
    style.meter_color = PG_ACCENT;
    style.panel_alpha = 0.0f;

    switch ((pg_screen)ui->screen) {
    case PG_SCREEN_PLANT:
        if (state->plant_count > 0u) {
            draw_plant_screen(renderer, view, state, ui, graphics);
        }
        break;
    case PG_SCREEN_CALENDAR:
        draw_calendar_screen(renderer, view, state, ui, &style);
        break;
    case PG_SCREEN_CHOOSER:
        draw_chooser_screen(renderer, view, ui, graphics, &state->fx);
        break;
    case PG_SCREEN_JOURNAL:
    case PG_SCREEN_AWAY:
        draw_journal_screen(renderer, view, state, ui, graphics);
        break;
    case PG_SCREEN_DAMAGED:
    case PG_SCREEN_REPLANT:
        draw_modal_screen(renderer, view, ui, graphics);
        break;
    default:
        break;
    }
    if (ui->help_open) {
        pg_ui_draw_help_card(renderer, view);
    }
}

/* ---- pg_update: one 60 Hz frame ----------------------------------------
 *
 * Animation, UI and input. Advances no biology whatsoever -- that is
 * pg_advance's job and it is driven by the wall clock, not by frames. Keeping
 * the two apart is what lets a 30-day absence and a 30-day-fast-forward
 * produce identical state, and it is why this function may be called at any
 * rate, or not at all, without changing the plant. (The juice in pg_fx does
 * advance here, and is never read by the plant.)
 */
static void apply_verb(pg_state *state, uint8_t verb, uint8_t param)
{
    pg_action_result result;
    bool happened;

    if (verb >= (uint8_t)PG_VERB_COUNT || state->plant_count == 0u) return;
    happened = pg_actions_apply(state, 0u, (pg_verb)verb, param, &result);
    pg_feedback_after_verb(state, 0u, (pg_verb)verb, param, &result,
                           happened);
}

void pg_update(pg_state *state, const pg_input *in, double step_seconds)
{
    pg_verb verb;

    if (state == NULL || in == NULL) {
        return;
    }
    pg_fx_step(&state->fx, (float)step_seconds);

    /* The chooser commits on its confirm step rather than acting on a verb.
     * This runs before the plant_count check: a chooser exists precisely
     * for the plant that is not there yet. */
    if (state->ui.screen == (uint8_t)PG_SCREEN_CHOOSER &&
        state->ui.chooser_step == (uint8_t)PG_CHOOSER_CONFIRM &&
        (in->confirm || in->pointer_pressed) && !state->ui.help_open) {
        const pg_species *species =
            pg_content_species(state->ui.chooser_species);
        pg_plant_init(&state->plants[0], state->ui.chooser_species,
                      state->ui.chooser_pot, (uint8_t)PG_SPOT_DEFAULT,
                      state->anchor.last_wall_s);
        if (species != NULL) {
            (void)snprintf(state->plants[0].name, sizeof state->plants[0].name,
                           "%s", species->default_plant_name);
        }
        if (state->plant_count == 0u) state->plant_count = 1u;
        state->replant_offered = false;
        state->ui.chooser_step = (uint8_t)PG_CHOOSER_SPECIES;
        state->ui.screen = (uint8_t)PG_SCREEN_PLANT;
        state->ui.previous = (uint8_t)PG_SCREEN_PLANT;
        state->fx.primed = false;
        pg_fx_note(&state->fx, (uint8_t)PG_TONE_GOOD, 0xffu, "Planted",
                   "Settled into its pot. Check the soil before you water: "
                   "press C.");
        pg_fx_burst(&state->fx, PG_PARTICLE_SOIL, (float)PG_POT_CX,
                    (float)PG_POT_RIM_Y, 12);
        pg_audio_push(state, (uint8_t)PG_AUDIO_POT_SET, 1.0f, 1.0f);
        return;
    }

    /* The two decision screens: Enter opens the chooser. */
    if ((state->ui.screen == (uint8_t)PG_SCREEN_REPLANT ||
         state->ui.screen == (uint8_t)PG_SCREEN_DAMAGED) &&
        (in->confirm || in->pointer_pressed) && !state->ui.help_open) {
        state->ui.screen = (uint8_t)PG_SCREEN_CHOOSER;
        state->ui.previous = (uint8_t)PG_SCREEN_CHOOSER;
        state->ui.chooser_step = (uint8_t)PG_CHOOSER_SPECIES;
        kilix_ui_focus_init(&state->ui.chooser, (size_t)PG_SPECIES_COUNT, 4u);
        return;
    }

    /* The UI gets first refusal. A key that moved a menu cursor must not also
     * water the plant. */
    state->ui.request_verb = PG_NO_VERB;
    if (pg_ui_input(&state->ui, in, state)) {
        uint8_t requested = state->ui.request_verb;
        state->ui.request_verb = PG_NO_VERB;
        if (requested != PG_NO_VERB &&
            state->ui.screen == (uint8_t)PG_SCREEN_PLANT &&
            state->plant_count > 0u) {
            apply_verb(state, requested, state->ui.request_param);
        } else if (in->move_x != 0 || in->move_y != 0) {
            pg_audio_push(state, (uint8_t)PG_AUDIO_UI_MOVE, 0.6f, 1.0f);
        }
        pg_feedback_watch(state);
        return;
    }
    if (state->plant_count == 0u) {
        return;
    }
    if (state->ui.screen != (uint8_t)PG_SCREEN_PLANT) {
        pg_feedback_watch(state);
        return;
    }
    verb = pg_actions_verb_for_input(in);
    if (verb < PG_VERB_COUNT) {
        /* Keep the toolbar's focus on the tool the key used. */
        int slot;
        for (slot = 0; slot < PG_TOOLBAR_SLOTS; ++slot) {
            if (PG_TOOLBAR[slot].verb == (uint8_t)verb) {
                state->ui.tool = (uint8_t)slot;
            }
        }
        apply_verb(state, (uint8_t)verb, 0u);
    }
    pg_feedback_watch(state);
}
