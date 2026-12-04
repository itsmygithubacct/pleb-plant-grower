/*
 * pg_greenhouse — see pg_greenhouse.h.
 *
 * Every player-visible string here is scanned against the myth blocklist by
 * tests/test_content.py.
 */
#include "pg_greenhouse.h"

#include "pg_content.h"
#include "pg_plant.h"
#include "pg_sim.h"
#include "pg_state.h"
#include "pg_time.h"

#include <stdio.h>
#include <string.h>

/* Mirrors pg_sim.c, which owns them; the start state must agree with the
 * structure the simulation would have grown from the same points. */
#define PG_GH_POINTS_PER_LEAF 1500u
#define PG_GH_POINTS_PER_VINE 800u

#define PG_GH_DAY_S 86400.0
#define PG_GH_RECOVER_TICKS 48u        /* twelve hours at "well" or better */

/* 00:00 UTC on the 8th of each month of 2027: a fixed, ordinary year, so a
 * commission's season never depends on when it is played. */
static const int64_t PG_GH_MONTH_EPOCH[12] = {
    INT64_C(1799366400), INT64_C(1802044800), INT64_C(1804464000),
    INT64_C(1807142400), INT64_C(1809734400), INT64_C(1812412800),
    INT64_C(1815004800), INT64_C(1817683200), INT64_C(1820361600),
    INT64_C(1822953600), INT64_C(1825632000), INT64_C(1828224000)
};

static const pg_commission PG_COMMISSIONS[PG_COMMISSION_COUNT] = {
    {
        "first-cutting", "A first cutting",
        "A rooted pothos cutting in a plastic pot, going to a new home on "
        "Friday. Keep it happy until then.",
        "Check the soil before you water. Lifting the pot tells you the rest.",
        PG_SPECIES_POTHOS, PG_POT_NURSERY, PG_SPOT_ONE_METRE,
        5u, 9u, 6u, PG_GOAL_SURVIVE, 0u, 1u, 2600u, 3000u, 9500u, 0u
    },
    {
        "leave-it-be", "Leave it be",
        "A snake plant, freshly watered by someone keen. The client will "
        "collect it in a week. Mostly, it needs you not to help.",
        "A succulent leaf holds water for weeks. Wet soil is the danger here.",
        PG_SPECIES_SNAKE, PG_POT_NURSERY, PG_SPOT_ONE_METRE,
        6u, 10u, 7u, PG_GOAL_SURVIVE, 0u, 1u, 3000u, 8600u, 9500u, 0u
    },
    {
        "the-collapse", "The collapse",
        "Somebody's peace lily has flopped flat over the side of its pot. "
        "They think it is dead. Bring it back to them standing.",
        "A collapsed peace lily is thirsty, not finished. Water it right "
        "through, then let it be.",
        PG_SPECIES_PEACE_LILY, PG_POT_NURSERY, PG_SPOT_ONE_METRE,
        6u, 8u, 3u, PG_GOAL_RECOVER, 0u, 2u, 9000u, 600u, 2500u, 0u
    },
    {
        "a-new-leaf", "A new leaf",
        "A pothos in old clay, about to put out a leaf. Help it get there.",
        "Clay dries from the sides as well as the top. Bright, indirect light "
        "is what pays for a leaf.",
        PG_SPECIES_POTHOS, PG_POT_TERRACOTTA, PG_SPOT_ONE_METRE,
        6u, 9u, 8u, PG_GOAL_LEAVES, 1u, 2u, 10150u, 3000u, 9500u, 0u
    },
    {
        "no-hole", "No hole at the bottom",
        "A peace lily that has stood for days in a lovely pot with no hole "
        "in it, its roots in the water at the bottom. The client will not "
        "hear of changing the pot.",
        "The plastic liner lifts out of the sleeve. Leave it out to drain "
        "and water it out there; back in the sleeve, a day at most.",
        PG_SPECIES_PEACE_LILY, PG_POT_CACHEPOT, PG_SPOT_ONE_METRE,
        5u, 9u, 6u, PG_GOAL_SURVIVE, 0u, 2u, 8200u, 2500u, 9500u, 110u
    },
    {
        "radiator", "Over the radiator",
        "A calathea someone put on the shelf above the radiator in January. "
        "Its edges are starting to crisp.",
        "Dry, warm air crisps calathea edges. A better spot does more than "
        "any amount of misting.",
        PG_SPECIES_CALATHEA, PG_POT_GLAZED, PG_SPOT_RADIATOR_SHELF,
        1u, 9u, 8u, PG_GOAL_SURVIVE, 0u, 1u, 4000u, 4500u, 9000u, 0u
    },
    {
        "specimen", "Towards a specimen",
        "A pothos just short of maturity, wanted for a shop window. Grow it "
        "on.",
        "Growth is light, water and food in balance, and none of them in "
        "excess.",
        PG_SPECIES_POTHOS, PG_POT_GLAZED, PG_SPOT_ONE_METRE,
        7u, 9u, 10u, PG_GOAL_STAGE, PG_STAGE_MATURE, 1u, 7550u, 3500u, 9500u, 0u
    },
    {
        "first-flower", "First flower",
        "A mature peace lily with a bud just showing. The client would love "
        "to see it open.",
        "A spathe is never promised: keep the light good and the roots "
        "sound, and give it a week.",
        PG_SPECIES_PEACE_LILY, PG_POT_GLAZED, PG_SPOT_SILL_SOUTH,
        6u, 9u, 9u, PG_GOAL_SPATHE, 0u, 2u, 12000u, 7000u, 9500u, 0u
    }
};

const pg_commission *pg_commission_get(size_t index)
{
    return index < (size_t)PG_COMMISSION_COUNT ? &PG_COMMISSIONS[index] : NULL;
}

double pg_speed_rate(uint8_t speed)
{
    switch (speed) {
    case PG_SPEED_GENTLE:  return 1200.0;   /* a day in 72 s */
    case PG_SPEED_HURRIED: return 4800.0;   /* a day in 18 s */
    case PG_SPEED_BRISK:
    default:               return 2400.0;   /* a day in 36 s */
    }
}

const char *pg_speed_name(uint8_t speed)
{
    switch (speed) {
    case PG_SPEED_GENTLE:  return "Gentle";
    case PG_SPEED_HURRIED: return "Hurried";
    case PG_SPEED_BRISK:
    default:               return "Brisk";
    }
}

pg_now pg_run_now(const pg_run *run)
{
    pg_now now;
    int64_t elapsed;

    memset(&now, 0, sizeof now);
    if (run == NULL) return now;
    elapsed = (int64_t)run->virtual_s;
    now.wall_s = run->start_wall_s + elapsed;
    /* The boot clock moves with the wall clock, so the reconciler sees an
     * ordinary uninterrupted session and never a jump. */
    now.boot_s = INT64_C(1000) + elapsed;
    memset(now.boot_id, 0x5a, sizeof now.boot_id);
    now.tz_offset_minutes = 0;
    return now;
}

void pg_run_start(pg_run *run, pg_state *state, uint8_t commission,
                  uint8_t speed, uint64_t seed)
{
    const pg_commission *c = pg_commission_get(commission);
    const pg_species *species;
    pg_plant *plant;
    pg_now now;
    uint32_t wanted;
    size_t index;

    if (run == NULL || state == NULL) return;
    if (c == NULL) c = &PG_COMMISSIONS[0];
    memset(run, 0, sizeof *run);
    run->commission = commission < PG_COMMISSION_COUNT ? commission : 0u;
    run->speed = speed < (uint8_t)PG_SPEED_COUNT ? speed
                                                 : (uint8_t)PG_SPEED_BRISK;
    run->end = (uint8_t)PG_RUN_PLAYING;
    run->start_wall_s = PG_GH_MONTH_EPOCH[(c->month - 1u) % 12u] +
                        (int64_t)c->start_hour * 3600;

    pg_init(state, seed);
    state->plant_count = 1u;
    state->first_run_wall_s = run->start_wall_s;
    now = pg_run_now(run);
    pg_time_anchor_set(&state->anchor, now);
    state->anchor.established = true;

    plant = &state->plants[0];
    pg_plant_init(plant, c->species, c->pot, c->spot, run->start_wall_s);
    species = pg_content_species(c->species);
    if (species != NULL) {
        (void)snprintf(plant->name, sizeof plant->name, "%s",
                       species->default_plant_name);
    }
    plant->growth_points = c->start_points;
    plant->growth_stage = pg_plant_stage_for_points(c->start_points);
    plant->moisture_top = c->start_moisture;
    plant->moisture_bottom = c->start_moisture;
    plant->turgor = c->start_turgor;
    plant->shock = 0u;
    /* Four care ticks an hour. Past the species' tolerance the roots are
     * already rotting, and they keep on rotting while the liner stays in a
     * pot with no hole: since 0.2.4 that is what makes "No hole at the
     * bottom" a commission that doing nothing loses. */
    plant->soggy_ticks = (uint32_t)c->start_soggy_hours * 4u;
    plant->life_state = (uint8_t)PG_LIFE_ACTIVE;
    /* The structure those points would have grown, so that nothing appears
     * on the first frame that the player did not earn. */
    wanted = 2u + c->start_points / PG_GH_POINTS_PER_LEAF;
    if (wanted > (uint32_t)PG_LEAF_MAX) wanted = (uint32_t)PG_LEAF_MAX;
    while ((uint32_t)plant->leaf_count < wanted) {
        if (!pg_plant_add_leaf(plant, 0u)) break;
    }
    if (species != NULL &&
        (species->flags & (uint8_t)PG_FLAG_TRAILING) != 0u) {
        wanted = c->start_points / PG_GH_POINTS_PER_VINE;
        if (wanted > (uint32_t)PG_VINE_MAX) wanted = (uint32_t)PG_VINE_MAX;
        while ((uint32_t)plant->vine_count < wanted) {
            uint8_t before = plant->vine_count;
            pg_plant_vine_extend(plant, plant->light_debt);
            if (plant->vine_count == before) break;
        }
    }
    /* A light history to match where it has been living: good light, and
     * for a plant in bud, the light that set the bud. */
    if (species != NULL) {
        uint16_t history = species->dli_thriving_c;
        if (c->goal == (uint8_t)PG_GOAL_SPATHE &&
            species->dli_flower_c > history) {
            history = (uint16_t)(species->dli_flower_c +
                                 species->dli_flower_c / 4u);
        }
        for (index = 0u; index < (size_t)PG_DLI_RING; ++index) {
            plant->dli_ring[index] = history;
        }
    }
    if (c->goal == (uint8_t)PG_GOAL_SPATHE) {
        plant->spathe_state = (uint8_t)PG_SPATHE_BUDDING;
    }

    run->start_leaves = plant->leaf_count;
    run->start_stage = plant->growth_stage;
    run->last_care_s = state->clock.care_seconds_total;
    state->ui.screen = (uint8_t)PG_SCREEN_PLANT;
    state->ui.previous = (uint8_t)PG_SCREEN_PLANT;
}

double pg_run_days_elapsed(const pg_run *run)
{
    return run != NULL ? run->virtual_s / PG_GH_DAY_S : 0.0;
}

static uint32_t health_score(uint8_t health)
{
    switch (health) {
    case PG_HEALTH_THRIVING:   return 4u;
    case PG_HEALTH_HEALTHY:    return 3u;
    case PG_HEALTH_THIRSTY:    return 2u;
    case PG_HEALTH_DISTRESSED: return 1u;
    default:                   return 0u;
    }
}

bool pg_run_goal_met(const pg_run *run, const pg_state *state)
{
    const pg_commission *c;
    const pg_plant *plant;
    uint8_t health;

    if (run == NULL || state == NULL || state->plant_count == 0u) return false;
    c = pg_commission_get(run->commission);
    plant = &state->plants[0];
    if (c == NULL || plant->life_state == (uint8_t)PG_LIFE_DEAD) return false;
    health = pg_plant_health(plant);
    switch ((pg_goal_kind)c->goal) {
    case PG_GOAL_SURVIVE:
        /* Still standing, not just still alive: a plant handed back
         * thirsty passes, one handed back in distress does not. */
        return health <= (uint8_t)PG_HEALTH_THIRSTY;
    case PG_GOAL_RECOVER:
        return run->well_ticks >= PG_GH_RECOVER_TICKS;
    case PG_GOAL_LEAVES:
        return plant->leaf_count >= run->start_leaves + c->goal_value;
    case PG_GOAL_STAGE:
        return plant->growth_stage >= c->goal_value;
    case PG_GOAL_SPATHE:
        return plant->spathe_state == (uint8_t)PG_SPATHE_OPEN ||
               plant->flower_count > 0u;
    default:
        return false;
    }
}

/* Goals that are an achievement end the run the moment they happen; goals
 * that are endurance run to the deadline. */
static bool goal_ends_early(uint8_t goal)
{
    return goal != (uint8_t)PG_GOAL_SURVIVE;
}

float pg_run_goal_progress(const pg_run *run, const pg_state *state)
{
    static const uint32_t THRESHOLDS[PG_STAGE_COUNT] = {0u, 2000u, 8000u,
                                                         20000u};
    const pg_commission *c;
    const pg_plant *plant;
    float f = 0.0f;

    if (run == NULL || state == NULL || state->plant_count == 0u) return 0.0f;
    c = pg_commission_get(run->commission);
    if (c == NULL) return 0.0f;
    plant = &state->plants[0];
    switch ((pg_goal_kind)c->goal) {
    case PG_GOAL_SURVIVE:
        f = (float)(pg_run_days_elapsed(run) / (double)c->days);
        break;
    case PG_GOAL_RECOVER:
        f = (float)run->well_ticks / (float)PG_GH_RECOVER_TICKS;
        break;
    case PG_GOAL_LEAVES: {
        /* Leaves are paid for in points; show the points towards the next. */
        uint32_t base = (uint32_t)(run->start_leaves - 2u) *
                        PG_GH_POINTS_PER_LEAF;
        uint32_t need = (uint32_t)c->goal_value * PG_GH_POINTS_PER_LEAF;
        uint32_t have = plant->growth_points > base
                      ? plant->growth_points - base : 0u;
        f = (float)have / (float)need;
        if (plant->leaf_count >= run->start_leaves + c->goal_value) f = 1.0f;
        else if (f > 0.95f) f = 0.95f;
        break;
    }
    case PG_GOAL_STAGE: {
        uint32_t target = THRESHOLDS[c->goal_value < PG_STAGE_COUNT
                                     ? c->goal_value : 1u];
        uint32_t from = c->start_points;
        f = target > from
          ? (float)(plant->growth_points > from ? plant->growth_points - from
                                                : 0u) /
            (float)(target - from)
          : 1.0f;
        break;
    }
    case PG_GOAL_SPATHE:
        f = plant->spathe_state == (uint8_t)PG_SPATHE_OPEN ||
            plant->flower_count > 0u
          ? 1.0f : (float)(pg_run_days_elapsed(run) / 7.0) * 0.9f;
        break;
    default:
        break;
    }
    if (f < 0.0f) f = 0.0f;
    if (f > 1.0f) f = 1.0f;
    return f;
}

uint8_t pg_run_stars_for(bool goal_met, uint32_t care_score)
{
    if (!goal_met) return 0u;
    if (care_score >= 800u) return 3u;
    if (care_score >= 550u) return 2u;
    return 1u;
}

static void finish(pg_run *run, const pg_state *state, pg_run_end end)
{
    const pg_commission *c = pg_commission_get(run->commission);
    bool met;
    double multiplier;

    run->end = (uint8_t)end;
    if (end == PG_RUN_ABANDONED) {
        run->stars = 0u;
        run->score = 0u;
        return;
    }
    run->care_score = run->ticks_scored > 0u
        ? (uint32_t)((run->health_points * 1000u) /
                     ((uint64_t)run->ticks_scored * 4u))
        : 0u;
    met = end != PG_RUN_DIED && pg_run_goal_met(run, state);
    run->goal_bonus = met ? 500u : 0u;
    run->time_bonus = 0u;
    if (met && end == PG_RUN_GOAL_MET && c != NULL) {
        double left_h = ((double)c->days * PG_GH_DAY_S - run->virtual_s) /
                        3600.0;
        if (left_h > 0.0) run->time_bonus = (uint32_t)(left_h * 3.0);
    }
    multiplier = run->speed == (uint8_t)PG_SPEED_HURRIED ? 1.5
               : (run->speed == (uint8_t)PG_SPEED_GENTLE ? 1.0 : 1.25);
    if (met) {
        run->score = (uint32_t)((double)(run->care_score + run->goal_bonus +
                                         run->time_bonus) * multiplier);
    } else {
        run->score = run->care_score / 2u;
    }
    run->stars = pg_run_stars_for(met, run->care_score);
}

bool pg_run_step(pg_run *run, pg_state *state, double real_seconds)
{
    const pg_commission *c;
    const pg_plant *plant;
    pg_now now;

    if (run == NULL || state == NULL ||
        run->end != (uint8_t)PG_RUN_PLAYING) {
        return false;
    }
    c = pg_commission_get(run->commission);
    if (c == NULL) return false;
    if (real_seconds > 0.0) {
        run->virtual_s += real_seconds * pg_speed_rate(run->speed);
    }
    if (run->virtual_s > (double)c->days * PG_GH_DAY_S) {
        run->virtual_s = (double)c->days * PG_GH_DAY_S;
    }
    now = pg_run_now(run);
    if (now.wall_s - state->anchor.last_wall_s >=
        (int64_t)PG_CARE_TICK_SECONDS) {
        pg_catchup_report report;
        (void)pg_advance(state, now, &report);
    }

    /* Score every care tick that has passed, at the health it ended on. */
    plant = &state->plants[0];
    while (run->last_care_s + (uint64_t)PG_CARE_TICK_SECONDS <=
           state->clock.care_seconds_total) {
        uint8_t health = pg_plant_health(plant);
        run->last_care_s += (uint64_t)PG_CARE_TICK_SECONDS;
        run->health_points += health_score(health);
        run->ticks_scored += 1u;
        if (health <= (uint8_t)PG_HEALTH_HEALTHY) {
            run->well_ticks += 1u;
        } else {
            run->well_ticks = 0u;
        }
    }

    if (plant->life_state == (uint8_t)PG_LIFE_DEAD) {
        finish(run, state, PG_RUN_DIED);
        return true;
    }
    if (goal_ends_early(c->goal) && pg_run_goal_met(run, state)) {
        finish(run, state, PG_RUN_GOAL_MET);
        return true;
    }
    if (run->virtual_s >= (double)c->days * PG_GH_DAY_S) {
        finish(run, state, PG_RUN_TIME_UP);
        return true;
    }
    return false;
}

void pg_run_note_action(pg_run *run, bool warned)
{
    if (run == NULL) return;
    if (run->verbs_used < UINT16_MAX) run->verbs_used += 1u;
    if (warned && run->warned_used < UINT16_MAX) run->warned_used += 1u;
}

void pg_run_abandon(pg_run *run)
{
    if (run == NULL || run->end != (uint8_t)PG_RUN_PLAYING) return;
    run->end = (uint8_t)PG_RUN_ABANDONED;
    run->stars = 0u;
    run->score = 0u;
}

void pg_run_goal_text(const pg_commission *c, char *out, size_t capacity)
{
    static const char *const STAGES[PG_STAGE_COUNT] = {
        "establishing", "growing", "mature", "specimen"
    };
    if (out == NULL || capacity == 0u) return;
    if (c == NULL) {
        out[0] = '\0';
        return;
    }
    switch ((pg_goal_kind)c->goal) {
    case PG_GOAL_SURVIVE:
        (void)snprintf(out, capacity, "Keep it well for %u days.",
                       (unsigned)c->days);
        break;
    case PG_GOAL_RECOVER:
        (void)snprintf(out, capacity,
                       "Bring it back to well, and keep it there for half a "
                       "day, within %u days.", (unsigned)c->days);
        break;
    case PG_GOAL_LEAVES:
        (void)snprintf(out, capacity, "Grow %u new leaf%s within %u days.",
                       (unsigned)c->goal_value,
                       c->goal_value == 1u ? "" : "s", (unsigned)c->days);
        break;
    case PG_GOAL_STAGE:
        (void)snprintf(out, capacity, "Grow it to %s within %u days.",
                       STAGES[c->goal_value < PG_STAGE_COUNT
                              ? c->goal_value : 1u],
                       (unsigned)c->days);
        break;
    case PG_GOAL_SPATHE:
        (void)snprintf(out, capacity, "See a spathe open within %u days.",
                       (unsigned)c->days);
        break;
    default:
        out[0] = '\0';
        break;
    }
}
