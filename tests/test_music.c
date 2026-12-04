/*
 * test_music — the four loops are valid, audible, bounded and repeatable,
 * and mixed the way 0.2.4 rebalanced them.
 *
 * Every music scene has a song, and chip-sequencer accepts each one. Each
 * renders to sound, not silence, and keeps comfortably below full scale, so
 * it sits under the effects. The same song rendered twice gives identical
 * samples, which is chip-sequencer's determinism contract held at our end.
 * The moods also differ: no two scenes render the same opening.
 *
 * Since 0.2.4 (the play-test called the old soundtrack poor):
 *   - the score passes pg_music_lint (ranges, no strong-beat clashes, no
 *     note outliving its envelope);
 *   - the four loops sit within 2 dB of each other, so a scene change is
 *     not a jump in level;
 *   - each is soft-edged: the RMS of the sample-to-sample difference is a
 *     small fraction of the RMS, which a sine-like voice keeps low and a
 *     square-wave lead (0.2.0 measured 0.20 to 0.24) does not.
 */
#include "pg_music.h"

#include "pg_audio.h"

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(condition) do { \
    if (!(condition)) { \
        (void)fprintf(stderr, "%s:%d: CHECK failed: %s\n", \
                      __FILE__, __LINE__, #condition); \
        return false; \
    } \
} while (0)

#define FRAMES (44100u * 20u)

static int16_t A[FRAMES];
static int16_t B[FRAMES];
static int16_t FIRST[PG_MUSIC_SCENE_COUNT][4096];

static bool render(const chipseq_song *song, int16_t *out)
{
    static chipseq seq;
    chipseq_options options;
    char error[128];
    size_t done = 0u;

    pg_music_options(&options, 44100u);
    CHECK(chipseq_init(&seq, &options));
    if (!chipseq_music_play(&seq, song, true, error, sizeof error)) {
        (void)fprintf(stderr, "music: %s\n", error);
        chipseq_shutdown(&seq);
        return false;
    }
    chipseq_flush_commands(&seq);
    while (done < FRAMES) {
        size_t block = FRAMES - done < 1024u ? FRAMES - done : 1024u;
        chipseq_render_s16(&seq, out + done, block);
        done += block;
    }
    chipseq_shutdown(&seq);
    return true;
}

static double ENERGY[PG_MUSIC_SCENE_COUNT];

static bool test_lint(void)
{
    char error[160];
    if (!pg_music_lint(error, sizeof error)) {
        (void)fprintf(stderr, "music lint: %s\n", error);
        return false;
    }
    (void)printf("  score lint         clean\n");
    return true;
}

static bool test_songs(void)
{
    uint32_t scene;

    CHECK(pg_music_song((uint32_t)PG_MUSIC_SCENE_COUNT) == NULL);
    for (scene = 0u; scene < (uint32_t)PG_MUSIC_SCENE_COUNT; ++scene) {
        const chipseq_song *song = pg_music_song(scene);
        char error[128];
        size_t index;
        int peak = 0;
        uint64_t energy = 0u;
        uint64_t edge = 0u;
        double brightness;

        CHECK(song != NULL);
        if (!chipseq_song_validate(song, error, sizeof error)) {
            (void)fprintf(stderr, "music %u: %s\n", (unsigned)scene, error);
            CHECK(false);
        }
        CHECK(render(song, A));
        CHECK(render(song, B));
        CHECK(memcmp(A, B, sizeof A) == 0);
        for (index = 0u; index < FRAMES; ++index) {
            int v = A[index] < 0 ? -A[index] : A[index];
            if (v > peak) peak = v;
            energy += (uint64_t)((int64_t)A[index] * A[index]);
            if (index > 0u) {
                int64_t d = (int64_t)A[index] - A[index - 1u];
                edge += (uint64_t)(d * d);
            }
        }
        ENERGY[scene] = (double)energy / (double)FRAMES;
        brightness = energy > 0u
                     ? __builtin_sqrt((double)edge / (double)energy) : 1.0;
        (void)printf("  %-12s peak %5d  rms %5d  edge %.3f\n", song->name,
                     peak, (int)__builtin_sqrt(ENERGY[scene]), brightness);
        CHECK(peak > 1000);          /* audible */
        CHECK(peak < 24000);         /* and leaves room for the effects */
        CHECK(brightness < 0.12);    /* soft-edged, not buzzy */
        memcpy(FIRST[scene], A + 44100u, sizeof FIRST[scene]);
    }
    {
        double low = ENERGY[0], high = ENERGY[0];
        for (scene = 1u; scene < (uint32_t)PG_MUSIC_SCENE_COUNT; ++scene) {
            if (ENERGY[scene] < low) low = ENERGY[scene];
            if (ENERGY[scene] > high) high = ENERGY[scene];
        }
        /* 2 dB of power is a ratio of 10^0.2 = 1.585. */
        CHECK(low > 0.0 && high / low < 1.585);
    }
    for (scene = 1u; scene < (uint32_t)PG_MUSIC_SCENE_COUNT; ++scene) {
        uint32_t other;
        for (other = 0u; other < scene; ++other) {
            CHECK(memcmp(FIRST[scene], FIRST[other], sizeof FIRST[0]) != 0);
        }
    }
    return true;
}

/* Steps the player the way app_step does, at 60 steps a second, rendering
 * each step's audio, and returns the RMS of the last `measure` steps. */
static double run_player(pg_music_player *player, chipseq *seq,
                         uint32_t scene, float gain, unsigned steps,
                         unsigned measure)
{
    static int16_t block[735];
    double energy = 0.0;
    size_t count = 0u;
    unsigned step;

    for (step = 0u; step < steps; ++step) {
        size_t index;
        pg_music_player_step(player, seq, scene, gain, 1.0 / 60.0);
        chipseq_render_s16(seq, block, 735u);
        if (step + measure < steps) continue;
        for (index = 0u; index < 735u; ++index) {
            energy += (double)block[index] * (double)block[index];
        }
        count += 735u;
    }
    return count > 0u ? __builtin_sqrt(energy / (double)count) : 0.0;
}

/* The game's player: a change of mood fades to silence and then starts the
 * new loop, at the player's volume rather than at full scale. */
static bool test_player(void)
{
    static chipseq seq;
    chipseq_options options;
    pg_music_player player;
    double first, fading, second;
    uint16_t order = 99u, row = 99u;

    pg_music_options(&options, 44100u);
    CHECK(chipseq_init(&seq, &options));
    pg_music_player_init(&player);
    first = run_player(&player, &seq, PG_MUSIC_GROWING_DAY, 0.25f, 300u, 240u);
    CHECK(player.scene == (uint32_t)PG_MUSIC_GROWING_DAY);
    CHECK(first > 200.0);
    /* The change: the old loop fades out over its fade ticks. */
    fading = run_player(&player, &seq, PG_MUSIC_STRESSED, 0.25f, 90u, 20u);
    CHECK(player.switch_s > 0.0);
    CHECK(fading < first * 0.1);
    /* Then the new loop starts from its top, at the same volume: before
     * 0.2.4 it came back at full scale, about 12 dB louder. */
    second = run_player(&player, &seq, PG_MUSIC_STRESSED, 0.25f, 300u, 240u);
    CHECK(player.switch_s <= 0.0);
    CHECK(chipseq_music_position(&seq, &order, &row, NULL));
    CHECK(order < 16u);
    (void)printf("  player             first %.0f  fading %.0f  next %.0f\n",
                 first, fading, second);
    CHECK(second > first * 0.5 && second < first * 2.0);
    /* And the player's level still moves the volume. */
    second = run_player(&player, &seq, PG_MUSIC_STRESSED, 0.0625f, 120u, 60u);
    CHECK(second < first * 0.5);
    chipseq_shutdown(&seq);
    return true;
}

int main(void)
{
    if (!test_lint() || !test_songs() || !test_player()) {
        (void)fprintf(stderr, "music: FAILED\n");
        return 1;
    }
    (void)printf("music: PASS\n");
    return 0;
}
