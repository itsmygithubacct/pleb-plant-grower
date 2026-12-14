/*
 * test_profile — the records survive, and losing them costs only records.
 *
 * The codec round trips. Every single-bit flip either decodes to a sane
 * profile or is refused. Truncations are refused. The store round trips
 * through a real directory and defaults when the file is absent. The
 * bookkeeping keeps the best, never a worse one, and opens commissions in
 * order.
 */
#if !defined(_XOPEN_SOURCE)
#define _XOPEN_SOURCE 700
#endif
#include "pg_pad.h"
#include "pg_profile.h"

#include "pg_save.h"
#include "pg_state.h"

#include <ftw.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define CHECK(condition) do { \
    if (!(condition)) { \
        (void)fprintf(stderr, "%s:%d: CHECK failed: %s\n", \
                      __FILE__, __LINE__, #condition); \
        return false; \
    } \
} while (0)

static void sample(pg_profile *profile)
{
    size_t index;

    pg_profile_defaults(profile);
    profile->reduce_motion = true;
    profile->backdrop_auto = false;
    profile->speed = (uint8_t)PG_SPEED_HURRIED;
    profile->pad_layout = (uint8_t)PG_PAD_LAYOUT_SWAPPED;
    profile->sessions = 12u;
    profile->seconds_played = 98765u;
    profile->actions = 4321u;
    profile->waterings = 210u;
    profile->feeds = 17u;
    profile->leaves_seen = 9u;
    profile->plants_started = 3u;
    profile->commissions_played = 20u;
    profile->commissions_won = 14u;
    for (index = 0u; index < (size_t)PG_COMMISSION_COUNT; ++index) {
        profile->best_stars[index] = (uint8_t)(index % 4u);
        profile->best_score[index] = (uint32_t)(1000u + index * 37u);
    }
}

static bool test_codec(void)
{
    pg_profile in;
    pg_profile out;
    uint8_t bytes[PG_PROFILE_MAX_PAYLOAD];
    size_t size = 0u;
    size_t bit;
    size_t cut;

    sample(&in);
    CHECK(pg_profile_encode(&in, bytes, sizeof bytes, &size));
    CHECK(size == pg_profile_encoded_size());
    CHECK(size <= (size_t)PG_PROFILE_MAX_PAYLOAD);
    pg_profile_defaults(&out);
    CHECK(pg_profile_decode(&out, bytes, size));
    CHECK(memcmp(&in, &out, sizeof in) == 0);

    for (bit = 0u; bit < size * 8u; ++bit) {
        uint8_t mutated[PG_PROFILE_MAX_PAYLOAD];
        pg_profile decoded;
        size_t index;
        memcpy(mutated, bytes, size);
        mutated[bit / 8u] ^= (uint8_t)(1u << (bit % 8u));
        pg_profile_defaults(&decoded);
        if (pg_profile_decode(&decoded, mutated, size)) {
            CHECK(decoded.speed < (uint8_t)PG_SPEED_COUNT);
            for (index = 0u; index < (size_t)PG_COMMISSION_COUNT; ++index) {
                CHECK(decoded.best_stars[index] <= 3u);
            }
        }
    }
    for (cut = 0u; cut < size; ++cut) {
        CHECK(!pg_profile_decode(&out, bytes, cut));
    }
    /* An insane profile is never written. */
    in.speed = 9u;
    CHECK(!pg_profile_encode(&in, bytes, sizeof bytes, &size));
    in.speed = (uint8_t)PG_SPEED_HURRIED;
    in.pad_layout = 2u;
    CHECK(!pg_profile_encode(&in, bytes, sizeof bytes, &size));
    return true;
}

/* A v1 record (0.2.0 to 0.2.3) is the v2 record without the pad layout
 * byte after the three preferences. It still loads, everything kept, with
 * the standard layout. */
static bool test_v1(void)
{
    pg_profile in;
    pg_profile out;
    uint8_t v2[PG_PROFILE_MAX_PAYLOAD];
    uint8_t v1[PG_PROFILE_MAX_PAYLOAD];
    size_t size = 0u;

    sample(&in);
    CHECK(pg_profile_encode(&in, v2, sizeof v2, &size));
    CHECK(v2[0] == 2u && v2[1] == 0u && v2[2] == 0u && v2[3] == 0u);
    CHECK(v2[7] == (uint8_t)PG_PAD_LAYOUT_SWAPPED);
    v1[0] = 1u;
    memcpy(v1 + 1, v2 + 1, 6u);
    memcpy(v1 + 7, v2 + 8, size - 8u);
    pg_profile_defaults(&out);
    CHECK(pg_profile_decode(&out, v1, size - 1u));
    CHECK(out.pad_layout == (uint8_t)PG_PAD_LAYOUT_STANDARD);
    in.pad_layout = (uint8_t)PG_PAD_LAYOUT_STANDARD;
    CHECK(memcmp(&in, &out, sizeof in) == 0);
    /* The sizes are not interchangeable between versions. */
    CHECK(!pg_profile_decode(&out, v1, size));
    v2[0] = 1u;
    CHECK(!pg_profile_decode(&out, v2, size));
    return true;
}

static int remove_entry(const char *path, const struct stat *info, int flag,
                        struct FTW *walk)
{
    (void)info;
    (void)flag;
    (void)walk;
    return remove(path);
}

static bool test_store(void)
{
    char template[] = "/tmp/pg-profile-XXXXXX";
    char link[sizeof template + sizeof "/share"];
    char *directory = mkdtemp(template);
    pg_store *store;
    pg_profile in;
    pg_profile out;
    pg_profile defaults;
    bool ok = true;

    CHECK(directory != NULL);
    CHECK(unsetenv("PLEB_PLANT_CONFIG_HOME") == 0);
    (void)snprintf(link, sizeof link, "%s/share", directory);
    CHECK(symlink(".", link) == 0);
    CHECK(setenv("XDG_DATA_HOME", link, 1) == 0);
    store = (pg_store *)calloc(1u, sizeof *store);
    CHECK(store != NULL);
    pg_profile_defaults(&defaults);
    if (!pg_store_open(store, directory)) {
        free(store);
        CHECK(false);
    }
    /* Absent is defaults, and still success. */
    if (!pg_profile_load(&out, store) ||
        memcmp(&out, &defaults, sizeof out) != 0) ok = false;
    sample(&in);
    if (ok && (!pg_profile_save(&in, store) ||
               !pg_profile_load(&out, store) ||
               memcmp(&in, &out, sizeof in) != 0)) ok = false;
    pg_store_close(store);

    /* Launch through the linked XDG root, change the saved profile, then
     * check that the embedding host sees the same record after reopening. */
    if (ok && pg_store_open(store, NULL)) {
        if (!pg_profile_load(&out, store) ||
            memcmp(&out, &in, sizeof in) != 0) ok = false;
        in.sessions += 1u;
        if (!pg_profile_save(&in, store)) ok = false;
        pg_store_close(store);
    } else {
        ok = false;
    }
    if (ok && pg_store_open(store, directory)) {
        if (!pg_profile_load(&out, store) ||
            memcmp(&out, &in, sizeof in) != 0) ok = false;
        pg_store_close(store);
    } else {
        ok = false;
    }
    /* A store that never opened still hands back defaults, and refuses to
     * save. */
    memset(store, 0, sizeof *store);
    if (ok && (!pg_profile_load(&out, store) ||
               memcmp(&out, &defaults, sizeof out) != 0 ||
               pg_profile_save(&in, store))) ok = false;
    free(store);
    (void)nftw(directory, remove_entry, 8, FTW_DEPTH | FTW_PHYS);
    CHECK(ok);
    return true;
}

static bool test_bookkeeping(void)
{
    pg_profile profile;
    pg_run run;

    pg_profile_defaults(&profile);
    CHECK(pg_profile_commission_open(&profile, 0u));
    CHECK(pg_profile_commission_open(&profile, 1u));
    CHECK(!pg_profile_commission_open(&profile, 2u));
    CHECK(!pg_profile_commission_open(&profile, PG_COMMISSION_COUNT));

    memset(&run, 0, sizeof run);
    run.commission = 1u;
    run.end = (uint8_t)PG_RUN_TIME_UP;
    run.stars = 2u;
    run.score = 900u;
    CHECK(pg_profile_record_run(&profile, &run));
    CHECK(profile.best_stars[1] == 2u && profile.best_score[1] == 900u);
    CHECK(pg_profile_commission_open(&profile, 2u));

    /* A worse run changes nothing but the tallies. */
    run.stars = 1u;
    run.score = 300u;
    CHECK(!pg_profile_record_run(&profile, &run));
    CHECK(profile.best_stars[1] == 2u && profile.best_score[1] == 900u);
    CHECK(profile.commissions_played == 2u && profile.commissions_won == 2u);

    /* An abandoned run counts as played and nothing more. */
    run.end = (uint8_t)PG_RUN_ABANDONED;
    run.stars = 3u;
    run.score = 99999u;
    CHECK(!pg_profile_record_run(&profile, &run));
    CHECK(profile.best_stars[1] == 2u);
    CHECK(profile.commissions_played == 3u && profile.commissions_won == 2u);
    CHECK(pg_profile_total_stars(&profile) == 2u);
    return true;
}

int main(void)
{
    int failures = 0;

    if (!test_codec()) failures += 1;
    if (!test_v1()) failures += 1;
    if (!test_store()) failures += 1;
    if (!test_bookkeeping()) failures += 1;
    if (failures != 0) {
        (void)fprintf(stderr, "profile: %d FAILED\n", failures);
        return 1;
    }
    (void)printf("profile: PASS\n");
    return 0;
}
