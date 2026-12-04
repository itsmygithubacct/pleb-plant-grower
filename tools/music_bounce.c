/*
 * music_bounce — render each music loop to a WAV for listening.
 *
 *   make music-bounce            -> build/music/<scene>.wav
 *
 * Each file is one full pass of the loop plus its first four seconds again,
 * so the seam where it repeats can be heard. The rendering uses the same
 * engine options as the game (pg_music_options) at the base music gain,
 * so what plays here is what plays at the default volumes.
 */
#include "pg_music.h"

#include "pg_audio.h"

#include <stdio.h>
#include <stdlib.h>

#define RATE 44100u

int main(int argc, char **argv)
{
    const char *dir = argc > 1 ? argv[1] : "build/music";
    uint32_t scene;
    int failures = 0;

    for (scene = 0u; scene < (uint32_t)PG_MUSIC_SCENE_COUNT; ++scene) {
        const chipseq_song *song = pg_music_song(scene);
        chipseq_options options;
        chipseq_song pass;
        uint64_t frames;
        char path[512];
        char error[160];

        /* One pass without looping gives the exact loop length. */
        pass = *song;
        pass.loop_order = CHIPSEQ_NO_LOOP;
        frames = chipseq_song_frames(&pass, RATE);
        pg_music_options(&options, RATE);
        options.volume = PG_MUSIC_BASE_GAIN;
        (void)snprintf(path, sizeof path, "%s/%s.wav", dir, song->name);
        if (!chipseq_bounce_wav(song, &options, path, frames + 4u * RATE,
                                error, sizeof error)) {
            (void)fprintf(stderr, "music-bounce: %s: %s\n", path, error);
            failures += 1;
            continue;
        }
        (void)printf("  %-12s %6.1f s loop -> %s\n", song->name,
                     (double)frames / (double)RATE, path);
    }
    return failures == 0 ? 0 : 1;
}
