/*
 * test_music — the four loops are valid, audible, bounded and repeatable.
 *
 * Every music scene has a song, and chip-sequencer accepts each one. Each
 * renders to sound, not silence, and keeps comfortably below full scale, so
 * it sits under the effects. The same song rendered twice gives identical
 * samples, which is chip-sequencer's determinism contract held at our end.
 * The moods also differ: no two scenes render the same opening.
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

#define FRAMES (44100u * 4u)

static int16_t A[FRAMES];
static int16_t B[FRAMES];
static int16_t FIRST[PG_MUSIC_SCENE_COUNT][4096];

static bool render(const chipseq_song *song, int16_t *out)
{
    static chipseq seq;
    chipseq_options options;
    char error[128];
    size_t done = 0u;

    chipseq_options_init(&options);
    options.sample_rate = 44100u;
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
        }
        (void)printf("  %-12s peak %5d  rms %5d\n", song->name, peak,
                     (int)(energy / FRAMES > 0u
                           ? (int)__builtin_sqrt((double)(energy / FRAMES))
                           : 0));
        CHECK(peak > 1000);          /* audible */
        CHECK(peak < 24000);         /* and leaves room for the effects */
        memcpy(FIRST[scene], A + 44100u, sizeof FIRST[scene]);
    }
    for (scene = 1u; scene < (uint32_t)PG_MUSIC_SCENE_COUNT; ++scene) {
        uint32_t other;
        for (other = 0u; other < scene; ++other) {
            CHECK(memcmp(FIRST[scene], FIRST[other], sizeof FIRST[0]) != 0);
        }
    }
    return true;
}

int main(void)
{
    if (!test_songs()) {
        (void)fprintf(stderr, "music: FAILED\n");
        return 1;
    }
    (void)printf("music: PASS\n");
    return 0;
}
