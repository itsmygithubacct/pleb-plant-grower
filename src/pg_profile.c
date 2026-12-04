/*
 * pg_profile — see pg_profile.h. The codec and the bookkeeping; the store
 * I/O sits in pg_store.c beside the other records.
 */
#include "pg_profile.h"

#include "pg_pad.h"
#include "pg_state.h"

#include "kilix_state_codec.h"

#include <string.h>

#define PG_PROFILE_TALLIES 9u

void pg_profile_defaults(pg_profile *profile)
{
    if (profile == NULL) return;
    memset(profile, 0, sizeof *profile);
    profile->backdrop_auto = true;
    profile->speed = (uint8_t)PG_SPEED_BRISK;
}

static size_t encoded_size_v1(void)
{
    return 4u                                   /* version          */
         + 3u                                   /* three prefs      */
         + 4u * PG_PROFILE_TALLIES              /* tallies          */
         + (size_t)PG_COMMISSION_COUNT * 5u;    /* stars + score    */
}

size_t pg_profile_encoded_size(void)
{
    return encoded_size_v1() + 1u;              /* + pad_layout     */
}

static bool profile_is_sane(const pg_profile *profile)
{
    size_t index;

    if (profile->speed >= (uint8_t)PG_SPEED_COUNT) return false;
    if (profile->pad_layout >= (uint8_t)PG_PAD_LAYOUT_COUNT) return false;
    for (index = 0u; index < (size_t)PG_COMMISSION_COUNT; ++index) {
        if (profile->best_stars[index] > 3u) return false;
    }
    return true;
}

bool pg_profile_encode(const pg_profile *profile, uint8_t *bytes,
                       size_t capacity, size_t *written)
{
    kilixstate_writer writer;
    const uint32_t tallies[PG_PROFILE_TALLIES] = {
        profile != NULL ? profile->sessions : 0u,
        profile != NULL ? profile->seconds_played : 0u,
        profile != NULL ? profile->actions : 0u,
        profile != NULL ? profile->waterings : 0u,
        profile != NULL ? profile->feeds : 0u,
        profile != NULL ? profile->leaves_seen : 0u,
        profile != NULL ? profile->plants_started : 0u,
        profile != NULL ? profile->commissions_played : 0u,
        profile != NULL ? profile->commissions_won : 0u
    };
    size_t index;
    bool ok;

    if (written != NULL) *written = 0u;
    if (profile == NULL || bytes == NULL || !profile_is_sane(profile)) {
        return false;
    }
    kilixstate_writer_init(&writer, bytes, capacity);
    ok = kilixstate_write_u32(&writer, PG_PROFILE_VERSION)
      && kilixstate_write_bool(&writer, profile->reduce_motion)
      && kilixstate_write_bool(&writer, profile->backdrop_auto)
      && kilixstate_write_u8(&writer, profile->speed)
      && kilixstate_write_u8(&writer, profile->pad_layout);
    for (index = 0u; ok && index < PG_PROFILE_TALLIES; ++index) {
        ok = kilixstate_write_u32(&writer, tallies[index]);
    }
    for (index = 0u; ok && index < (size_t)PG_COMMISSION_COUNT; ++index) {
        ok = kilixstate_write_u8(&writer, profile->best_stars[index])
          && kilixstate_write_u32(&writer, profile->best_score[index]);
    }
    if (!ok || kilixstate_writer_size(&writer) != pg_profile_encoded_size()) {
        return false;
    }
    if (written != NULL) *written = kilixstate_writer_size(&writer);
    return true;
}

static bool decode_profile(kilixstate_reader *reader, void *context,
                           bool v2)
{
    pg_profile *output = (pg_profile *)context;
    pg_profile candidate;
    uint32_t *tallies[PG_PROFILE_TALLIES];
    size_t index;
    bool ok;

    if (output == NULL) return false;
    pg_profile_defaults(&candidate);
    tallies[0] = &candidate.sessions;
    tallies[1] = &candidate.seconds_played;
    tallies[2] = &candidate.actions;
    tallies[3] = &candidate.waterings;
    tallies[4] = &candidate.feeds;
    tallies[5] = &candidate.leaves_seen;
    tallies[6] = &candidate.plants_started;
    tallies[7] = &candidate.commissions_played;
    tallies[8] = &candidate.commissions_won;
    ok = kilixstate_read_bool(reader, &candidate.reduce_motion)
      && kilixstate_read_bool(reader, &candidate.backdrop_auto)
      && kilixstate_read_u8(reader, &candidate.speed);
    if (ok && v2) ok = kilixstate_read_u8(reader, &candidate.pad_layout);
    for (index = 0u; ok && index < PG_PROFILE_TALLIES; ++index) {
        ok = kilixstate_read_u32(reader, tallies[index]);
    }
    for (index = 0u; ok && index < (size_t)PG_COMMISSION_COUNT; ++index) {
        ok = kilixstate_read_u8(reader, &candidate.best_stars[index])
          && kilixstate_read_u32(reader, &candidate.best_score[index]);
    }
    if (!ok || !kilixstate_reader_require_finished(reader) ||
        !profile_is_sane(&candidate)) {
        return false;
    }
    *output = candidate;
    return true;
}

static bool decode_profile_v1(kilixstate_reader *reader, void *context)
{
    return decode_profile(reader, context, false);
}

static bool decode_profile_v2(kilixstate_reader *reader, void *context)
{
    return decode_profile(reader, context, true);
}

bool pg_profile_decode(pg_profile *profile, const uint8_t *bytes, size_t size)
{
    kilixstate_migration migrations[2];

    if (profile == NULL || (bytes == NULL && size != 0u)) return false;
    migrations[0].version = UINT32_C(1);
    migrations[0].payload_size = encoded_size_v1();
    migrations[0].require_zero_tail = false;
    migrations[0].decode = decode_profile_v1;
    migrations[1].version = PG_PROFILE_VERSION;
    migrations[1].payload_size = pg_profile_encoded_size();
    migrations[1].require_zero_tail = false;
    migrations[1].decode = decode_profile_v2;
    return kilixstate_migrate(bytes, size, migrations, 2u, profile, NULL) ==
           KILIXSTATE_CODEC_OK;
}

static void add(uint32_t *tally, uint32_t amount)
{
    *tally = (*tally > UINT32_MAX - amount) ? UINT32_MAX : *tally + amount;
}

bool pg_profile_record_run(pg_profile *profile, const pg_run *run)
{
    size_t index;
    bool best = false;

    if (profile == NULL || run == NULL ||
        run->end == (uint8_t)PG_RUN_PLAYING) {
        return false;
    }
    add(&profile->commissions_played, 1u);
    if (run->end == (uint8_t)PG_RUN_ABANDONED) return false;
    if (run->stars > 0u) add(&profile->commissions_won, 1u);
    index = run->commission;
    if (index >= (size_t)PG_COMMISSION_COUNT) return false;
    if (run->stars > profile->best_stars[index]) {
        profile->best_stars[index] = run->stars;
        best = true;
    }
    if (run->score > profile->best_score[index]) {
        profile->best_score[index] = run->score;
        best = true;
    }
    return best;
}

bool pg_profile_commission_open(const pg_profile *profile, size_t index)
{
    if (index >= (size_t)PG_COMMISSION_COUNT) return false;
    if (index < 2u) return true;
    return profile != NULL && profile->best_stars[index - 1u] > 0u;
}

unsigned pg_profile_total_stars(const pg_profile *profile)
{
    unsigned total = 0u;
    size_t index;

    if (profile == NULL) return 0u;
    for (index = 0u; index < (size_t)PG_COMMISSION_COUNT; ++index) {
        total += profile->best_stars[index];
    }
    return total;
}
