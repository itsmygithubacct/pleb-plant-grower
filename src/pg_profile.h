/*
 * pg_profile — the player's records, kept apart from the plant.
 *
 * `profile.state` is the fourth record in the store. It holds the
 * preferences that 0.2 added, the lifetime tallies the Records screen
 * shows, and the best result for each Greenhouse commission.
 *
 * It is a record of its own rather than a second version of
 * `settings.state` for two reasons:
 *
 *   - settings v1 is a 13-byte contract that kilix-land and the save tests
 *     both pin;
 *   - a best score is not a preference.
 *
 * It is fail-soft in the same way settings are. If it cannot be read, the
 * player loses their records and nothing else. A profile that will not load
 * never stops the plant from being tended.
 */
#ifndef PG_PROFILE_H
#define PG_PROFILE_H

#include "pleb_plant_grower.h"

#include "pg_greenhouse.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* v2 (0.2.4) adds pad_layout. A v1 record still loads, with the standard
 * layout. */
#define PG_PROFILE_VERSION UINT32_C(2)
#define PG_PROFILE_MAX_PAYLOAD 512u

typedef struct pg_profile {
    /* preferences */
    bool reduce_motion;          /* no sway, shake, flash or card bob      */
    bool backdrop_auto;          /* the room follows the plant's spot      */
    uint8_t speed;               /* the Greenhouse speed last chosen       */
    uint8_t pad_layout;          /* a pg_pad_layout (v2)                   */

    /* lifetime tallies */
    uint32_t sessions;
    uint32_t seconds_played;
    uint32_t actions;            /* verbs that happened, every mode        */
    uint32_t waterings;
    uint32_t feeds;
    uint32_t leaves_seen;        /* new leaves while you were watching     */
    uint32_t plants_started;
    uint32_t commissions_played;
    uint32_t commissions_won;

    /* the best result for each commission */
    uint8_t best_stars[PG_COMMISSION_COUNT];
    uint32_t best_score[PG_COMMISSION_COUNT];
} pg_profile;

void pg_profile_defaults(pg_profile *profile);

/* The encoded size of a current (v2) record. */
size_t pg_profile_encoded_size(void);

bool pg_profile_encode(const pg_profile *profile, uint8_t *bytes,
                       size_t capacity, size_t *written);
/* False (and `profile` untouched) for anything that is not a sane v1 or v2
 * record. */
bool pg_profile_decode(pg_profile *profile, const uint8_t *bytes,
                       size_t size);

/* Fold a finished run into the records. Returns true when it set a new
 * best for its commission. */
bool pg_profile_record_run(pg_profile *profile, const pg_run *run);

/* A commission is open once the one before it has at least one star. The
 * first two are always open, so there is always a choice. */
bool pg_profile_commission_open(const pg_profile *profile, size_t index);

/* Total stars across every commission. */
unsigned pg_profile_total_stars(const pg_profile *profile);

/* Load and save through the store (pg_store.c). Load always succeeds:
 * absent, unreadable and wrong-version records all give defaults. */
bool pg_profile_load(pg_profile *out, pg_store *store);
bool pg_profile_save(const pg_profile *in, pg_store *store);

#endif /* PG_PROFILE_H */
