/*
 * pg_feedback — what the game says and shows after you do something.
 *
 * Before this existed, pressing `c` to check the soil did nothing visible at
 * all: the observation verbs were free, unlimited, and silent. The design's
 * most useful verb taught nothing because it answered nobody. This module is
 * the answer: every verb produces a note in the notebook column, in the
 * game's own register (what you find, what it means, what to do), and a
 * little physical response -- water falls, mist drifts, crumbs of mix jump.
 *
 * It also watches the plant between frames and marks the moments worth
 * marking: a leaf unfurling, a growth stage, a spathe opening, the first sign
 * of thirst. Notes are never guilt (GAME_DESIGN.md §10.4) and never name a
 * single cause where the honest answer is several (pg_advice.h).
 */
#ifndef PG_FEEDBACK_H
#define PG_FEEDBACK_H

#include "pleb_plant_grower.h"

#include "pg_actions.h"
#include "pg_care.h"
#include "pg_state.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* The note, the particles and the shake for one verb that was just applied
 * (or refused). `result` is what pg_actions_apply reported. */
void pg_feedback_after_verb(pg_state *state, uint8_t plant_index,
                            pg_verb verb, uint8_t param,
                            const pg_action_result *result, bool happened);

/* Compare the plant with what fx last saw and celebrate or flag changes.
 * Call once per frame after the simulation has had its say. */
void pg_feedback_watch(pg_state *state);

/* One line on what a verb is for, for the action list's detail pane. */
const char *pg_feedback_verb_blurb(pg_verb verb);

/* The verb's name, capitalised for a list row. Writes into `out`. */
void pg_feedback_verb_title(pg_verb verb, char *out, size_t capacity);

/* The tools-sheet cell that best pictures a verb. */
uint8_t pg_feedback_verb_tool(pg_verb verb);

/* What checking the soil finds, as a sentence; and what lifting the pot
 * tells you. Exposed for the tests, which pin the words to the levels. */
const char *pg_feedback_soil_words(const pg_plant *plant);
const char *pg_feedback_weight_words(const pg_plant *plant);

#endif /* PG_FEEDBACK_H */
