/*
 * pg_feedback — see pg_feedback.h.
 *
 * Every string here is player-visible and is scanned against the myth
 * blocklist by tests/test_content.py, the same as pg_advice.c.
 */
#include "pg_feedback.h"

#include "pg_advice.h"
#include "pg_content.h"
#include "pg_fx.h"
#include "pg_plant.h"
#include "pg_scene.h"
#include "pg_sim.h"

#include <ctype.h>
#include <stdio.h>
#include <string.h>

/* Where things happen, in the plant's own frame. */
#define CROWN_X ((float)PG_POT_CX)
#define CROWN_Y ((float)PG_POT_RIM_Y - 46.0f)
#define SOIL_Y  ((float)PG_POT_RIM_Y - 2.0f)

static const char *const STAGE_NAMES[PG_STAGE_COUNT] = {
    "establishing", "growing", "mature", "specimen"
};

const char *pg_feedback_soil_words(const pg_plant *plant)
{
    const pg_species *species;
    uint32_t threshold;
    uint16_t top;

    if (plant == NULL) return "";
    species = pg_content_species(plant->species_id);
    threshold = species != NULL ? species->thirst_threshold_l : 3000u;
    top = plant->moisture_top;
    if (top >= 8500u) return "Wet right to the surface. Leave it be.";
    if (top >= threshold + 2500u) return "Still damp at 2 cm. Not yet.";
    if (top >= threshold) return "Nearly dry at 2 cm. Check again soon.";
    if (top >= threshold / 2u) return "Dry at 2 cm. Water it thoroughly now.";
    return "Bone dry, and pulling away from the pot. Water it thoroughly.";
}

const char *pg_feedback_weight_words(const pg_plant *plant)
{
    uint16_t whole;

    if (plant == NULL) return "";
    whole = pg_care_moisture_whole_l(plant);
    if (whole >= 7500u) return "Heavy. Plenty of water down in the pot.";
    if (whole >= 4500u) return "A fair weight. There is water left below.";
    if (whole >= 2500u) return "Lighter than it was. Most of it is used.";
    return "Light as a feather. The whole root ball is dry.";
}

static const char *difficulty_words(uint8_t difficulty)
{
    switch (difficulty) {
    case 1:  return "forgiving";
    case 2:  return "easy-going";
    case 3:  return "particular";
    case 4:  return "fussy";
    default: return "devoted care";
    }
}

static const char *light_words(uint8_t band)
{
    switch (band) {
    case PG_LIGHT_LOW:             return "low light";
    case PG_LIGHT_MEDIUM:          return "medium light";
    case PG_LIGHT_BRIGHT_INDIRECT: return "bright light, no sun on the leaves";
    default:                       return "some direct sun";
    }
}

const char *pg_feedback_verb_blurb(pg_verb verb)
{
    switch (verb) {
    case PG_VERB_CHECK_SOIL:
        return "Press a finger into the top 2 cm. The most useful thing you "
               "can do, and it costs nothing.";
    case PG_VERB_LIFT_POT:
        return "Feel what the whole pot weighs. The top can be dry while the "
               "bottom is still wet.";
    case PG_VERB_LOOK_CLOSELY:
        return "Look the plant over for anything changing, and what could "
               "explain it.";
    case PG_VERB_READ_LABEL:
        return "The nursery label: what this plant wants, in plain words.";
    case PG_VERB_WATER_THOROUGHLY:
        return "Water until it runs from the hole, then let it drain. The "
               "right way, when the soil says so.";
    case PG_VERB_WATER_SIP:
        return "A small splash. It wets the top and does not reach the roots.";
    case PG_VERB_BOTTOM_SOAK:
        return "Stand the pot in water and let it drink from below. Remember "
               "to lift it out.";
    case PG_VERB_EMPTY_SAUCER:
        return "Tip out standing water. Roots sitting in it cannot breathe.";
    case PG_VERB_SLEEVE_LIFT:
        return "Lift the liner out of the decorative pot so it can drain.";
    case PG_VERB_SLEEVE_RETURN:
        return "Put the liner back into the decorative pot.";
    case PG_VERB_WATER_SOURCE:
        return "Water thoroughly with tap, filtered, distilled or rain water.";
    case PG_VERB_FEED_QUARTER:
        return "A weak feed. Gentle, and hard to get wrong.";
    case PG_VERB_FEED_HALF:
        return "Feed at half the label strength: what most houseplants want "
               "while they are growing.";
    case PG_VERB_FEED_FULL:
        return "Feed at full label strength. More than it can use; the rest "
               "stays behind as salt.";
    case PG_VERB_FLUSH:
        return "Run plenty of water through the pot to carry built-up salt "
               "out of the hole.";
    case PG_VERB_ROTATE:
        return "A quarter turn, so it does not lean toward the window.";
    case PG_VERB_WIPE:
        return "Wipe the dust off the leaves. Dust really does cut the light.";
    case PG_VERB_TRIM:
        return "Snip off damaged tissue. The scar stays; the plant looks "
               "tidier.";
    case PG_VERB_MOVE:
        return "Move it somewhere else: brighter, darker, warmer, steamier.";
    case PG_VERB_REPOT:
        return "Into a new pot one size up, with fresh mix.";
    case PG_VERB_REPOT_TWO_STEP:
        return "Into a pot two sizes up. The extra mix stays wet with no "
               "roots to use it.";
    case PG_VERB_REPOT_GRAVEL:
        return "Repot with a layer of gravel at the bottom. It holds a wet "
               "band of mix just above it.";
    case PG_VERB_CUTTING:
        return "Take a healthy piece and root it. A real chance of a fresh "
               "start, not a certainty.";
    case PG_VERB_TREAT_PESTS:
        return "Treat for pests. One round never finishes them.";
    case PG_VERB_MIST:
        return "Spray the leaves. The air is damp for a few minutes, then it "
               "is not.";
    default:
        return "";
    }
}

void pg_feedback_verb_title(pg_verb verb, char *out, size_t capacity)
{
    const char *name = pg_care_verb_name(verb);

    if (out == NULL || capacity == 0u) return;
    (void)snprintf(out, capacity, "%s", name != NULL ? name : "");
    if (out[0] != '\0') {
        out[0] = (char)toupper((unsigned char)out[0]);
    }
}

uint8_t pg_feedback_verb_tool(pg_verb verb)
{
    switch (verb) {
    case PG_VERB_CHECK_SOIL:       return (uint8_t)PG_TOOL_PROBE;
    case PG_VERB_LIFT_POT:         return (uint8_t)PG_TOOL_POT;
    case PG_VERB_LOOK_CLOSELY:     return (uint8_t)PG_TOOL_HYGROMETER;
    case PG_VERB_READ_LABEL:       return (uint8_t)PG_TOOL_TIEBACK;
    case PG_VERB_WATER_THOROUGHLY:
    case PG_VERB_WATER_SIP:        return (uint8_t)PG_TOOL_CAN;
    case PG_VERB_WATER_SOURCE:
    case PG_VERB_FLUSH:            return (uint8_t)PG_TOOL_JUG;
    case PG_VERB_BOTTOM_SOAK:
    case PG_VERB_EMPTY_SAUCER:     return (uint8_t)PG_TOOL_SAUCER;
    case PG_VERB_SLEEVE_LIFT:
    case PG_VERB_SLEEVE_RETURN:    return (uint8_t)PG_TOOL_POT;
    case PG_VERB_FEED_QUARTER:
    case PG_VERB_FEED_HALF:
    case PG_VERB_FEED_FULL:        return (uint8_t)PG_TOOL_FEED;
    case PG_VERB_ROTATE:           return (uint8_t)PG_TOOL_LAMP;
    case PG_VERB_WIPE:             return (uint8_t)PG_TOOL_CLOTH;
    case PG_VERB_TRIM:
    case PG_VERB_CUTTING:          return (uint8_t)PG_TOOL_SNIPS;
    case PG_VERB_MOVE:             return (uint8_t)PG_TOOL_THERMOMETER;
    case PG_VERB_REPOT:
    case PG_VERB_REPOT_TWO_STEP:   return (uint8_t)PG_TOOL_SOIL;
    case PG_VERB_REPOT_GRAVEL:     return (uint8_t)PG_TOOL_PEBBLES;
    case PG_VERB_TREAT_PESTS:      return (uint8_t)PG_TOOL_MISTER;
    case PG_VERB_MIST:             return (uint8_t)PG_TOOL_MISTER;
    default:                       return (uint8_t)PG_TOOL_TROWEL;
    }
}

static bool any_damage(const pg_plant *plant)
{
    uint8_t index;

    for (index = 0u; index < plant->leaf_count && index < PG_LEAF_MAX;
         ++index) {
        uint8_t mask = plant->leaves[index].damage_mask;
        if (mask != 0u && (mask & (uint8_t)PG_DAMAGE_TRIMMED) == 0u) {
            return true;
        }
    }
    for (index = 0u; index < plant->vine_count && index < PG_VINE_MAX;
         ++index) {
        uint8_t mask = plant->vine[index].damage_mask;
        if (mask != 0u && (mask & (uint8_t)PG_DAMAGE_TRIMMED) == 0u) {
            return true;
        }
    }
    return false;
}

void pg_feedback_after_verb(pg_state *state, uint8_t plant_index,
                            pg_verb verb, uint8_t param,
                            const pg_action_result *result, bool happened)
{
    pg_plant *plant;
    pg_fx *fx;
    char title[PG_FX_TITLE_BYTES];
    char text[PG_FX_NOTE_BYTES];
    uint8_t tone = (uint8_t)PG_TONE_INFO;
    uint8_t tool;
    bool trimmed_anything = false;

    if (state == NULL || plant_index >= state->plant_count) return;
    plant = &state->plants[plant_index];
    fx = &state->fx;
    tool = pg_feedback_verb_tool(verb);
    pg_feedback_verb_title(verb, title, sizeof title);
    text[0] = '\0';

    if (result != NULL && result->legality == PG_LEGAL_REFUSED) {
        pg_fx_note(fx, (uint8_t)PG_TONE_BAD, tool, title,
                   result->reason != NULL ? result->reason
                                          : "Not right now.");
        pg_fx_shake(fx, 0.8f);
        return;
    }
    if (!happened) return;
    fx->action_t = 0.0f;
    fx->action_tool = tool;
    fx->tally_actions += 1u;
    if (verb == PG_VERB_WATER_THOROUGHLY || verb == PG_VERB_WATER_SOURCE ||
        verb == PG_VERB_WATER_SIP || verb == PG_VERB_BOTTOM_SOAK) {
        fx->tally_waterings += 1u;
    }
    if (verb == PG_VERB_FEED_QUARTER || verb == PG_VERB_FEED_HALF ||
        verb == PG_VERB_FEED_FULL) {
        fx->tally_feeds += 1u;
    }

    switch (verb) {
    case PG_VERB_CHECK_SOIL:
        (void)snprintf(title, sizeof title, "The soil");
        (void)snprintf(text, sizeof text, "%s",
                       pg_feedback_soil_words(plant));
        pg_fx_burst(fx, PG_PARTICLE_SOIL, CROWN_X + 18.0f, SOIL_Y, 4);
        break;
    case PG_VERB_LIFT_POT:
        (void)snprintf(title, sizeof title, "The weight");
        (void)snprintf(text, sizeof text, "%s",
                       pg_feedback_weight_words(plant));
        pg_fx_shake(fx, 0.6f);
        break;
    case PG_VERB_LOOK_CLOSELY: {
        pg_care_env env = pg_sim_env_now(state, plant_index);
        const pg_advice *advice = pg_advice_current(
            plant, &env, state->clock.care_seconds_total);
        (void)snprintf(title, sizeof title, "A closer look");
        if (advice != NULL) {
            (void)snprintf(text, sizeof text, "%s%s%s",
                           advice->title != NULL ? advice->title : "",
                           advice->check != NULL ? " Check: " : "",
                           advice->check != NULL ? advice->check : "");
            tone = advice->urgency >= 2u ? (uint8_t)PG_TONE_WARN
                                         : (uint8_t)PG_TONE_INFO;
        } else {
            (void)snprintf(text, sizeof text,
                           "Nothing worrying. The newest growth looks right "
                           "for the light it grew in.");
            tone = (uint8_t)PG_TONE_GOOD;
        }
        break;
    }
    case PG_VERB_READ_LABEL: {
        const pg_species *species = pg_content_species(plant->species_id);
        (void)snprintf(title, sizeof title, "The label");
        if (species != NULL) {
            (void)snprintf(text, sizeof text,
                           "%s (%s). Wants %s. Care: %s.",
                           species->common_name, species->botanical_name,
                           light_words(species->light_ideal),
                           difficulty_words(species->difficulty));
        }
        break;
    }
    case PG_VERB_WATER_THOROUGHLY:
    case PG_VERB_WATER_SOURCE: {
        const pg_pot *pot = pg_content_pot(plant->pot_id);
        static const char *const SOURCES[4] = {
            "tap", "filtered", "distilled", "rain"
        };
        if (verb == PG_VERB_WATER_SOURCE && param < 4u) {
            (void)snprintf(text, sizeof text,
                           "Watered through with %s water.", SOURCES[param]);
        } else if (pot != NULL && !pot->has_drainage) {
            (void)snprintf(text, sizeof text,
                           "Watered. There is no hole, so every drop stays "
                           "in the pot.");
        } else {
            (void)snprintf(text, sizeof text,
                           "Watered until it ran from the hole.");
        }
        tone = (uint8_t)PG_TONE_GOOD;
        pg_fx_burst(fx, PG_PARTICLE_DROP, CROWN_X, SOIL_Y - 30.0f, 22);
        break;
    }
    case PG_VERB_WATER_SIP:
        (void)snprintf(text, sizeof text,
                       "A sip. It wets the top and stops there.");
        pg_fx_burst(fx, PG_PARTICLE_DROP, CROWN_X, SOIL_Y - 20.0f, 5);
        break;
    case PG_VERB_BOTTOM_SOAK:
        (void)snprintf(text, sizeof text,
                       "Standing in water. Lift it out once the surface "
                       "darkens.");
        break;
    case PG_VERB_EMPTY_SAUCER:
        (void)snprintf(text, sizeof text, "Standing water tipped away.");
        pg_fx_burst(fx, PG_PARTICLE_DROP, CROWN_X + 40.0f, SOIL_Y + 60.0f, 6);
        break;
    case PG_VERB_SLEEVE_LIFT:
        (void)snprintf(text, sizeof text,
                       "Lifted out of the cachepot into its liner.");
        pg_fx_shake(fx, 0.8f);
        break;
    case PG_VERB_SLEEVE_RETURN:
        (void)snprintf(text, sizeof text, "Back into the cachepot.");
        pg_fx_shake(fx, 0.8f);
        break;
    case PG_VERB_FEED_QUARTER:
    case PG_VERB_FEED_HALF:
    case PG_VERB_FEED_FULL:
        (void)snprintf(text, sizeof text, "Fed. It will use it as it grows.");
        tone = (uint8_t)PG_TONE_GOOD;
        pg_fx_burst(fx, PG_PARTICLE_SPARK, CROWN_X, SOIL_Y - 6.0f, 10);
        break;
    case PG_VERB_FLUSH:
        (void)snprintf(text, sizeof text,
                       "Flushed through. Salt leaves with the water.");
        pg_fx_burst(fx, PG_PARTICLE_DROP, CROWN_X, SOIL_Y - 30.0f, 30);
        break;
    case PG_VERB_ROTATE:
        (void)snprintf(text, sizeof text,
                       "A quarter turn, so the far side gets the light.");
        break;
    case PG_VERB_WIPE:
        (void)snprintf(text, sizeof text,
                       "Leaves wiped clean. More light reaches them now.");
        tone = (uint8_t)PG_TONE_GOOD;
        pg_fx_burst(fx, PG_PARTICLE_SPARK, CROWN_X, CROWN_Y, 8);
        break;
    case PG_VERB_TRIM:
        trimmed_anything = any_damage(plant);
        (void)snprintf(text, sizeof text, "%s",
                       trimmed_anything || plant->leaf_count == 0u
                       ? "Trimmed. The scar stays; it looks tidier."
                       : "Snipped. Nothing much needed trimming.");
        pg_fx_burst(fx, PG_PARTICLE_LEAF, CROWN_X, CROWN_Y, 5);
        break;
    case PG_VERB_MOVE: {
        const pg_spot *spot = pg_content_spot(plant->spot_id);
        (void)snprintf(text, sizeof text, "Moved to %s.",
                       spot != NULL ? spot->display_name : "a new spot");
        pg_fx_shake(fx, 1.0f);
        break;
    }
    case PG_VERB_REPOT:
    case PG_VERB_REPOT_TWO_STEP:
    case PG_VERB_REPOT_GRAVEL: {
        const pg_pot *pot = pg_content_pot(plant->pot_id);
        (void)snprintf(text, sizeof text,
                       "Repotted into the %s. It will sulk for a while.",
                       pot != NULL ? pot->display_name : "new pot");
        pg_fx_burst(fx, PG_PARTICLE_SOIL, CROWN_X, SOIL_Y, 14);
        pg_fx_shake(fx, 1.5f);
        break;
    }
    case PG_VERB_CUTTING:
        if (plant->life_state == (uint8_t)PG_LIFE_DEAD) {
            (void)snprintf(text, sizeof text,
                           "The cutting did not take. That was always the "
                           "risk.");
            tone = (uint8_t)PG_TONE_BAD;
        } else {
            (void)snprintf(text, sizeof text,
                           "The cutting took. A fresh start in the same pot.");
            tone = (uint8_t)PG_TONE_GOOD;
            pg_fx_burst(fx, PG_PARTICLE_SPARK, CROWN_X, CROWN_Y + 20.0f, 16);
        }
        break;
    case PG_VERB_TREAT_PESTS:
        (void)snprintf(text, sizeof text,
                       "Treated. Do it again in a week: the eggs are still "
                       "to hatch.");
        pg_fx_burst(fx, PG_PARTICLE_MIST, CROWN_X, CROWN_Y, 8);
        break;
    case PG_VERB_MIST:
        (void)snprintf(text, sizeof text,
                       "Misted. The air round it is damp for a few minutes.");
        pg_fx_burst(fx, PG_PARTICLE_MIST, CROWN_X - 30.0f, CROWN_Y, 14);
        break;
    default:
        break;
    }
    /* A warned action happened, truthfully: say why it was flagged. */
    if (result != NULL && result->legality == PG_LEGAL_WARNED &&
        result->reason != NULL) {
        (void)snprintf(text, sizeof text, "%s", result->reason);
        tone = (uint8_t)PG_TONE_WARN;
    }
    if (text[0] != '\0') {
        pg_fx_note(fx, tone, tool, title, text);
    }
}

void pg_feedback_watch(pg_state *state)
{
    pg_fx *fx;
    const pg_plant *plant;
    uint8_t health;
    uint8_t stage;
    uint8_t leaves;
    uint8_t vines;
    uint8_t spathe;

    if (state == NULL || state->plant_count == 0u) return;
    fx = &state->fx;
    plant = &state->plants[0];
    health = pg_plant_health(plant);
    stage = plant->growth_stage < (uint8_t)PG_STAGE_COUNT
          ? plant->growth_stage : (uint8_t)(PG_STAGE_COUNT - 1);
    leaves = plant->leaf_count;
    vines = plant->vine_count;
    spathe = plant->spathe_state;

    if (fx->primed) {
        if (health == (uint8_t)PG_HEALTH_DEAD &&
            fx->seen_health != (uint8_t)PG_HEALTH_DEAD) {
            pg_fx_note(fx, (uint8_t)PG_TONE_BAD, 0xffu, "Gone",
                       "It did not make it. That happens, and it is usually "
                       "the soil rather than you.");
            pg_fx_shake(fx, 2.5f);
        } else if (stage > fx->seen_stage) {
            char text[PG_FX_NOTE_BYTES];
            (void)snprintf(text, sizeof text,
                           "It has grown into a %s plant.",
                           STAGE_NAMES[stage]);
            pg_fx_note(fx, (uint8_t)PG_TONE_GOOD, 0xffu, "Growth!", text);
            pg_fx_burst(fx, PG_PARTICLE_SPARK, CROWN_X, CROWN_Y, 28);
            fx->flash = 1.0f;
        } else if (leaves > fx->seen_leaves) {
            fx->tally_leaves += (uint32_t)(leaves - fx->seen_leaves);
            pg_fx_note(fx, (uint8_t)PG_TONE_GOOD, 0xffu, "A new leaf",
                       "A new leaf is unfurling. Its size and colour are set "
                       "by the light it grows in now.");
            pg_fx_burst(fx, PG_PARTICLE_SPARK, CROWN_X, CROWN_Y - 10.0f, 12);
        } else if (vines > fx->seen_vines) {
            pg_fx_note(fx, (uint8_t)PG_TONE_GOOD, 0xffu, "Longer",
                       "The vine has put out another node.");
            pg_fx_burst(fx, PG_PARTICLE_SPARK, CROWN_X + 50.0f,
                        SOIL_Y + 20.0f, 8);
        }
        if (spathe == (uint8_t)PG_SPATHE_OPEN &&
            fx->seen_spathe != (uint8_t)PG_SPATHE_OPEN) {
            pg_fx_note(fx, (uint8_t)PG_TONE_GOOD, 0xffu, "In bloom",
                       "A white spathe has opened. That was never promised.");
            pg_fx_burst(fx, PG_PARTICLE_SPARK, CROWN_X, CROWN_Y - 10.0f, 24);
            fx->flash = 1.0f;
        }
        if (health != fx->seen_health && health != (uint8_t)PG_HEALTH_DEAD) {
            if (health == (uint8_t)PG_HEALTH_THIRSTY &&
                fx->seen_health < health) {
                pg_fx_note(fx, (uint8_t)PG_TONE_WARN, (uint8_t)PG_TOOL_PROBE,
                           "Drooping",
                           "The leaves have softened. Check the soil.");
            } else if (health == (uint8_t)PG_HEALTH_DISTRESSED &&
                       fx->seen_health < health) {
                pg_fx_note(fx, (uint8_t)PG_TONE_WARN, (uint8_t)PG_TOOL_HYGROMETER,
                           "Struggling",
                           "Something is wrong. Look closely, and check the "
                           "soil at depth before you water.");
            } else if (health == (uint8_t)PG_HEALTH_CRITICAL &&
                       fx->seen_health < health) {
                pg_fx_note(fx, (uint8_t)PG_TONE_BAD, (uint8_t)PG_TOOL_HYGROMETER,
                           "In trouble",
                           "It is in real trouble. Look closely now.");
                pg_fx_shake(fx, 1.5f);
            } else if (health <= (uint8_t)PG_HEALTH_HEALTHY &&
                       fx->seen_health >= (uint8_t)PG_HEALTH_THIRSTY) {
                pg_fx_note(fx, (uint8_t)PG_TONE_GOOD, 0xffu, "Perked up",
                           "The leaves are firm again.");
                pg_fx_burst(fx, PG_PARTICLE_SPARK, CROWN_X, CROWN_Y, 8);
            }
        }
    }
    fx->primed = true;
    fx->seen_health = health;
    fx->seen_stage = stage;
    fx->seen_leaves = leaves;
    fx->seen_vines = vines;
    fx->seen_spathe = spathe;
}
