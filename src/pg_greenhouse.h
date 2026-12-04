/*
 * pg_greenhouse — the Greenhouse mode: short commissions on a fast clock.
 *
 * The home plant lives on the real clock, and that cannot change: it is the
 * game's whole premise. But a game that only moves when you are away gives you
 * nothing to do while you are sitting in front of it. Greenhouse mode is
 * the other half. Each commission is one plant, a goal and a deadline of a
 * few days, played on a virtual clock where a day passes in about half a
 * minute.
 *
 * The simulation is the same one, unmodified. A commission is a separate
 * pg_state driven by pg_advance with a synthetic pg_now. The only
 * difference is how fast that clock is fed. Nothing here can touch the home
 * plant or its save.
 *
 * Speed is the difficulty, and it makes a real difference. At Gentle speed
 * a day takes 72 seconds, which gives you time to check before you act. At
 * Hurried it takes 18, and a calathea on a radiator dries out between two
 * glances at it.
 */
#ifndef PG_GREENHOUSE_H
#define PG_GREENHOUSE_H

#include "pleb_plant_grower.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define PG_COMMISSION_COUNT 8u

typedef enum pg_goal_kind {
    PG_GOAL_SURVIVE = 0,      /* alive, and not failing, at the deadline     */
    PG_GOAL_RECOVER = 1,      /* bring a struggling plant back to "well"    */
    PG_GOAL_LEAVES = 2,       /* grow `goal_value` new leaves                */
    PG_GOAL_STAGE = 3,        /* reach growth stage `goal_value`             */
    PG_GOAL_SPATHE = 4,       /* open a spathe                               */
    PG_GOAL_KIND_COUNT
} pg_goal_kind;

typedef enum pg_speed {
    PG_SPEED_GENTLE = 0,
    PG_SPEED_BRISK = 1,
    PG_SPEED_HURRIED = 2,
    PG_SPEED_COUNT
} pg_speed;

typedef enum pg_run_end {
    PG_RUN_PLAYING = 0,
    PG_RUN_GOAL_MET = 1,      /* finished early: the goal is done            */
    PG_RUN_TIME_UP = 2,       /* the deadline came                           */
    PG_RUN_DIED = 3,
    PG_RUN_ABANDONED = 4
} pg_run_end;

typedef struct pg_commission {
    const char *id;           /* stable: records are keyed by index AND id   */
    const char *title;
    const char *brief;        /* what the client says                        */
    const char *lesson;       /* the hint on the briefing card               */
    uint8_t species, pot, spot;
    uint8_t month;            /* 1..12: the season it is played in           */
    uint8_t start_hour;       /* local, 0..23                                */
    uint8_t days;             /* the deadline, in care days                  */
    uint8_t goal;             /* pg_goal_kind                                */
    uint8_t goal_value;
    uint8_t start_stage;
    uint32_t start_points;    /* growth points at the start                  */
    uint16_t start_moisture;  /* moisture_top and _bottom at the start       */
    uint16_t start_turgor;
    uint16_t start_soggy_hours; /* hours its roots have already stood wet    */
} pg_commission;

/* One commission being played. Plain data, so the shell holds it by value. */
typedef struct pg_run {
    uint8_t commission;
    uint8_t speed;
    uint8_t end;              /* pg_run_end */
    uint8_t stars;            /* 0..3, set when the run ends */
    int64_t start_wall_s;
    double virtual_s;         /* virtual seconds since the start */
    uint64_t last_care_s;     /* the care clock at the last score sample */
    uint64_t health_points;   /* sum over care ticks of a 0..4 health score */
    uint32_t ticks_scored;
    uint32_t well_ticks;      /* consecutive ticks at "well" or better */
    uint32_t score;
    uint32_t care_score;      /* 0..1000: how well it was kept */
    uint32_t goal_bonus;
    uint32_t time_bonus;
    uint16_t verbs_used;
    uint16_t warned_used;     /* actions taken against the stated advice */
    uint8_t start_leaves;
    uint8_t start_stage;
} pg_run;

const pg_commission *pg_commission_get(size_t index);

/* Virtual seconds per real second at a speed. */
double pg_speed_rate(uint8_t speed);
const char *pg_speed_name(uint8_t speed);

/* Set up `state` for a commission and start the run. */
void pg_run_start(pg_run *run, pg_state *state, uint8_t commission,
                  uint8_t speed, uint64_t seed);

/* The synthetic clock reading for the run's current virtual time. */
pg_now pg_run_now(const pg_run *run);

/* Move the virtual clock on by `real_seconds` at the run's speed, advance the
 * simulation, sample the score, and end the run if it is over. Returns true
 * when the run ended during this call. Does nothing once ended. */
bool pg_run_step(pg_run *run, pg_state *state, double real_seconds);

/* Count an action the player took, for the result card. */
void pg_run_note_action(pg_run *run, bool warned);

/* Stop the run now: the player walked away. Scores nothing. */
void pg_run_abandon(pg_run *run);

/* The goal, in a sentence. Writes into `out`. */
void pg_run_goal_text(const pg_commission *commission, char *out,
                      size_t capacity);

/* Progress towards the goal, 0..1, for the HUD. */
float pg_run_goal_progress(const pg_run *run, const pg_state *state);

/* Care days elapsed (fractional), and the deadline. */
double pg_run_days_elapsed(const pg_run *run);

/* Whether the goal is met in the current state. */
bool pg_run_goal_met(const pg_run *run, const pg_state *state);

/* Stars for a finished run's numbers. Exposed for the tests. */
uint8_t pg_run_stars_for(bool goal_met, uint32_t care_score);

#endif /* PG_GREENHOUSE_H */
