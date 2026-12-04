/*
 * pg_autopilot — see pg_autopilot.h.
 */
#include "pg_autopilot.h"

#include "pg_actions.h"
#include "pg_content.h"
#include "pg_plant.h"
#include "pg_sim.h"
#include "pg_state.h"

#include <string.h>

#define PG_AP_HOUR (UINT64_C(3600))
#define PG_AP_DAY  (UINT64_C(24) * PG_AP_HOUR)

void pg_autopilot_init(pg_autopilot *pilot)
{
    if (pilot == NULL) return;
    memset(pilot, 0, sizeof *pilot);
}

static bool allowed(const pg_state *state, pg_verb verb)
{
    return pg_actions_legality(state, 0u, verb, NULL) == PG_LEGAL_ALLOWED;
}

static bool pick(uint8_t *verb, uint8_t *param, pg_verb chosen)
{
    *verb = (uint8_t)chosen;
    *param = 0u;
    return true;
}

bool pg_autopilot_choose(pg_autopilot *pilot, const pg_state *state,
                         uint8_t *verb, uint8_t *param)
{
    const pg_plant *plant;
    const pg_species *species;
    const pg_pot *pot;
    pg_care_env env;
    uint64_t now;
    uint16_t threshold;
    uint16_t pests;

    if (pilot == NULL || state == NULL || verb == NULL || param == NULL ||
        state->plant_count == 0u) {
        return false;
    }
    plant = &state->plants[0];
    if (plant->life_state == (uint8_t)PG_LIFE_DEAD) return false;
    species = pg_content_species(plant->species_id);
    pot = pg_content_pot(plant->pot_id);
    env = pg_sim_env_now(state, 0u);
    now = state->clock.care_seconds_total;
    threshold = species != NULL ? species->thirst_threshold_l : 3000u;

    /* A soak or a flush in progress is finished by taking the pot out of
     * the water once its time is up. */
    if (plant->pending_action != (uint8_t)PG_PENDING_NONE) {
        if (now >= plant->pending_action_care_s) {
            pilot->watered_since_drain = false;
            return pick(verb, param, PG_VERB_EMPTY_SAUCER);
        }
        return false;
    }

    /* Water that ran through sits in the saucer: tip it out soon after. */
    if (pilot->watered_since_drain &&
        now >= plant->last_watered_care_s + PG_AP_HOUR / 2u) {
        pilot->watered_since_drain = false;
        return pick(verb, param, PG_VERB_EMPTY_SAUCER);
    }

    /* Back into the sleeve once the liner has had a day out and lifting it
     * says the bottom is no longer sodden. */
    if (pilot->sleeve_out && pot != NULL && pot->is_sleeve_liner &&
        now >= plant->last_drained_care_s + PG_AP_HOUR &&
        now >= pilot->sleeve_out_care_s + PG_AP_DAY &&
        plant->moisture_bottom < pg_content_saturation_level()) {
        pilot->sleeve_out = false;
        pilot->sleeve_returned = true;
        pilot->sleeve_back_care_s = now;
        return pick(verb, param, PG_VERB_SLEEVE_RETURN);
    }

    /* A liner in a pot with no hole stands in the water at the bottom. One
     * found there has been standing for who knows how long, so out it comes
     * at once; one it put back itself comes out again after a day. */
    if (pot != NULL && !pot->has_drainage && pot->is_sleeve_capable &&
        (!pilot->sleeve_returned ||
         now >= pilot->sleeve_back_care_s + PG_AP_DAY)) {
        pilot->sleeve_out = true;
        pilot->sleeve_out_care_s = now;
        return pick(verb, param, PG_VERB_SLEEVE_LIFT);
    }

    /* Look before acting. A person checks a few times a day, not every
     * minute; the check itself costs nothing and is the most useful verb. */
    if (now >= pilot->next_look_care_s) {
        pilot->next_look_care_s = now + 3u * PG_AP_HOUR;
        return pick(verb, param, PG_VERB_CHECK_SOIL);
    }

    /* Water when the top 2 cm says so, and only then -- unless lifting the
     * pot says the bottom is still sodden, which a dry top can hide. */
    if (plant->moisture_top < threshold &&
        plant->moisture_bottom < pg_content_saturation_level()) {
        if (pot != NULL && !pot->has_drainage && pot->is_sleeve_capable) {
            pilot->sleeve_out = true;
            pilot->sleeve_out_care_s = now;
            return pick(verb, param, PG_VERB_SLEEVE_LIFT);
        }
        if (allowed(state, PG_VERB_WATER_THOROUGHLY)) {
            pilot->watered_since_drain = true;
            return pick(verb, param, PG_VERB_WATER_THOROUGHLY);
        }
        /* A pot with no hole: a measured sip rather than a flood. */
        return pick(verb, param, PG_VERB_WATER_SIP);
    }

    /* Pests are dealt with when they are seen. */
    pests = plant->pest_gnats;
    if (plant->pest_mites > pests) pests = plant->pest_mites;
    if (plant->pest_mealy > pests) pests = plant->pest_mealy;
    if (pests >= 2500u) {
        return pick(verb, param, PG_VERB_TREAT_PESTS);
    }

    /* Feed lightly, in season, on the species' own interval. */
    if (env.is_growing_season && plant->nutrition < 5000u && species != NULL &&
        now >= pilot->last_feed_care_s +
               (uint64_t)species->feed_interval_days * PG_AP_DAY &&
        allowed(state, PG_VERB_FEED_HALF)) {
        pilot->last_feed_care_s = now;
        return pick(verb, param, PG_VERB_FEED_HALF);
    }

    /* Clean leaves, and a quarter turn now and then so it grows evenly. */
    if (now >= pilot->last_wipe_care_s + 6u * PG_AP_DAY &&
        env.is_daylight) {
        pilot->last_wipe_care_s = now;
        return pick(verb, param, PG_VERB_WIPE);
    }
    if (now >= pilot->last_rotate_care_s + 3u * PG_AP_DAY &&
        env.is_daylight) {
        pilot->last_rotate_care_s = now;
        return pick(verb, param, PG_VERB_ROTATE);
    }
    return false;
}
