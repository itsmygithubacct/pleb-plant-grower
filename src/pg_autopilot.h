/*
 * pg_autopilot — a sensible caretaker, written down.
 *
 * Three jobs share it. The title screen's attract demo plays with it, so a
 * player who walks away sees the game being played well. The commission
 * tests use it as an oracle: every commission must be winnable by a caretaker
 * that only follows the game's own advice, and losable by one that does
 * nothing. And it is the plainest statement in the code of what "good care"
 * means here: check first, water when the soil says so, empty the saucer,
 * feed lightly in season, keep the leaves clean and turned, and deal with
 * pests when they appear. A pot with no hole holds water at the bottom for
 * as long as the liner sits in it, so it lifts the liner out as soon as it
 * finds one there, and after that puts it back for a day at most.
 *
 * It never takes an action the rules warn against, and it never reads
 * anything a player could not see.
 */
#ifndef PG_AUTOPILOT_H
#define PG_AUTOPILOT_H

#include "pleb_plant_grower.h"

#include "pg_care.h"

#include <stdbool.h>
#include <stdint.h>

typedef struct pg_autopilot {
    uint64_t next_look_care_s;     /* it checks the soil every few hours */
    uint64_t last_rotate_care_s;
    uint64_t last_wipe_care_s;
    uint64_t last_feed_care_s;
    uint64_t sleeve_out_care_s;    /* when it last lifted the liner out */
    uint64_t sleeve_back_care_s;   /* when it last put the liner back */
    bool watered_since_drain;      /* a thorough water fills the saucer */
    bool sleeve_out;
    bool sleeve_returned;          /* it has put a liner back at least once */
} pg_autopilot;

void pg_autopilot_init(pg_autopilot *pilot);

/* The next thing to do, if anything. Returns false when the plant is best
 * left alone right now. `param` is the verb's parameter (pot, spot, source)
 * and is always 0 for the verbs the autopilot uses. The caller applies it
 * with pg_actions_apply. */
bool pg_autopilot_choose(pg_autopilot *pilot, const pg_state *state,
                         uint8_t *verb, uint8_t *param);

#endif /* PG_AUTOPILOT_H */
