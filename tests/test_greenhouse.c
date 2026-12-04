/*
 * test_greenhouse — the commissions are fair, and the clock is the real one.
 *
 * What these tests check:
 *
 *   - **Winnable.** Every commission is won, with at least one star, at
 *     every speed, by the autopilot: a caretaker that only follows the
 *     game's own advice. A commission that good care cannot win is a bug.
 *   - **Losable.** Doing nothing loses most commissions. A mode where
 *     neglect scores the same as care is not a game.
 *   - **Speed is pacing, not physics.** The same care, at Gentle and at
 *     Hurried, ends with the same plant. The virtual clock is fed in
 *     different-sized steps, and pg_advance must not care.
 *   - **Scoring.** Stars are monotone in care, and an abandoned run scores
 *     nothing.
 */
#include "pg_greenhouse.h"

#include "pg_actions.h"
#include "pg_autopilot.h"
#include "pg_plant.h"
#include "pg_state.h"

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

static pg_state STATE;

/* Play one commission to the end: `care` drives the autopilot, otherwise
 * nothing is done at all. Frames are 1/60 s of real time. */
static void play(pg_run *run, uint8_t commission, uint8_t speed, bool care,
                 uint64_t seed)
{
    pg_autopilot pilot;
    int frames = 0;

    pg_autopilot_init(&pilot);
    pg_run_start(run, &STATE, commission, speed, seed);
    while (run->end == (uint8_t)PG_RUN_PLAYING && frames < 60 * 60 * 30) {
        uint8_t verb;
        uint8_t param;
        (void)pg_run_step(run, &STATE, 1.0 / 60.0);
        /* A person acts at most a few times a second. */
        if (care && (frames % 20) == 0 &&
            pg_autopilot_choose(&pilot, &STATE, &verb, &param)) {
            pg_action_result result;
            (void)pg_actions_apply(&STATE, 0u, (pg_verb)verb, param, &result);
            pg_run_note_action(run, result.legality != PG_LEGAL_ALLOWED);
        }
        frames += 1;
    }
}

static const char *end_name(uint8_t end)
{
    switch (end) {
    case PG_RUN_GOAL_MET: return "goal met";
    case PG_RUN_TIME_UP:  return "time up";
    case PG_RUN_DIED:     return "died";
    case PG_RUN_ABANDONED: return "abandoned";
    default:              return "playing";
    }
}

static bool test_winnable_and_losable(void)
{
    size_t index;
    unsigned lost_to_neglect = 0u;

    for (index = 0u; index < (size_t)PG_COMMISSION_COUNT; ++index) {
        const pg_commission *c = pg_commission_get(index);
        uint8_t speed;
        pg_run neglect;

        for (speed = 0u; speed < (uint8_t)PG_SPEED_COUNT; ++speed) {
            pg_run run;
            play(&run, (uint8_t)index, speed, true, 7u + index);
            (void)printf("  %-15s %-7s care:    %-8s %u stars, care %4u, "
                         "score %5u, %.1f days, %u actions\n",
                         c->id, pg_speed_name(speed), end_name(run.end),
                         (unsigned)run.stars, (unsigned)run.care_score,
                         (unsigned)run.score, pg_run_days_elapsed(&run),
                         (unsigned)run.verbs_used);
            CHECK(run.end == (uint8_t)PG_RUN_GOAL_MET ||
                  run.end == (uint8_t)PG_RUN_TIME_UP);
            CHECK(run.stars >= 1u);
            CHECK(run.warned_used == 0u);
        }
        play(&neglect, (uint8_t)index, (uint8_t)PG_SPEED_BRISK, false,
             7u + index);
        (void)printf("  %-15s %-7s neglect: %-8s %u stars, care %4u, "
                     "score %5u\n", c->id, "Brisk", end_name(neglect.end),
                     (unsigned)neglect.stars, (unsigned)neglect.care_score,
                     (unsigned)neglect.score);
        if (neglect.stars == 0u) lost_to_neglect += 1u;
        /* Until 0.2.4 the cachepot commission was the easiest star in the
         * game, won by doing nothing at all. Its roots now start the run
         * already past the peace lily's soggy tolerance, so leaving the
         * liner in the trap rots them. */
        if (strcmp(c->id, "no-hole") == 0) {
            CHECK(neglect.stars == 0u);
            CHECK(neglect.end == (uint8_t)PG_RUN_TIME_UP);
        }
    }
    (void)printf("  neglect lost %u of %u commissions\n", lost_to_neglect,
                 (unsigned)PG_COMMISSION_COUNT);
    CHECK(lost_to_neglect >= 6u);
    return true;
}

/* The same elapsed virtual time, fed at two speeds with no care at all,
 * must give the same plant: the speed changes the step size and nothing
 * else. */
static bool test_speed_is_pacing(void)
{
    static pg_state other;
    pg_run a;
    pg_run b;
    int frames;

    pg_run_start(&a, &STATE, 0u, (uint8_t)PG_SPEED_GENTLE, 99u);
    for (frames = 0; frames < 60 * 72 * 2; ++frames) {
        (void)pg_run_step(&a, &STATE, 1.0 / 60.0);
    }
    pg_run_start(&b, &other, 0u, (uint8_t)PG_SPEED_HURRIED, 99u);
    for (frames = 0; frames < 60 * 18 * 2; ++frames) {
        (void)pg_run_step(&b, &other, 1.0 / 60.0);
    }
    CHECK(STATE.clock.care_seconds_total == other.clock.care_seconds_total);
    CHECK(memcmp(&STATE.plants[0], &other.plants[0],
                 sizeof STATE.plants[0]) == 0);
    return true;
}

static bool test_scoring(void)
{
    pg_run run;
    uint32_t care;
    uint8_t last = 0u;

    CHECK(pg_run_stars_for(false, 1000u) == 0u);
    for (care = 0u; care <= 1000u; care += 50u) {
        uint8_t stars = pg_run_stars_for(true, care);
        CHECK(stars >= 1u && stars <= 3u);
        CHECK(stars >= last);
        last = stars;
    }
    CHECK(last == 3u);

    pg_run_start(&run, &STATE, 1u, (uint8_t)PG_SPEED_BRISK, 5u);
    (void)pg_run_step(&run, &STATE, 3.0);
    pg_run_abandon(&run);
    CHECK(run.end == (uint8_t)PG_RUN_ABANDONED);
    CHECK(run.score == 0u && run.stars == 0u);
    CHECK(!pg_run_step(&run, &STATE, 1.0));
    return true;
}

static bool test_table(void)
{
    size_t index;
    char goal[160];

    CHECK(pg_commission_get(PG_COMMISSION_COUNT) == NULL);
    for (index = 0u; index < (size_t)PG_COMMISSION_COUNT; ++index) {
        const pg_commission *c = pg_commission_get(index);
        size_t other;
        CHECK(c != NULL && c->id != NULL && c->title != NULL);
        CHECK(c->month >= 1u && c->month <= 12u && c->days >= 2u);
        CHECK(c->goal < (uint8_t)PG_GOAL_KIND_COUNT);
        pg_run_goal_text(c, goal, sizeof goal);
        CHECK(goal[0] != '\0');
        for (other = 0u; other < index; ++other) {
            CHECK(strcmp(pg_commission_get(other)->id, c->id) != 0);
        }
    }
    return true;
}

int main(void)
{
    int failures = 0;

    if (!test_table()) failures += 1;
    if (!test_scoring()) failures += 1;
    if (!test_speed_is_pacing()) failures += 1;
    if (!test_winnable_and_losable()) failures += 1;
    if (failures != 0) {
        (void)fprintf(stderr, "greenhouse: %d FAILED\n", failures);
        return 1;
    }
    (void)printf("greenhouse: PASS\n");
    return 0;
}
