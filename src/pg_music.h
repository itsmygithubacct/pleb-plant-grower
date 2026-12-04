/*
 * pg_music — four quiet loops for the four music scenes.
 *
 * Until 0.2, pg_music_scene() chose a mood and nothing ever played it. 0.2.0
 * gave each mood an eight-bar loop on a bright pulse lead over a running
 * sixteenth-note arpeggio. Play-testing called it poor, so 0.2.4 replaces it.
 *
 * Each loop is now sixteen bars in two eight-bar halves, authored as a chord,
 * a bass line and an eighth-note melody per bar. They are expanded at start-up
 * into chip-sequencer patterns in static storage, on six voices:
 *
 *   - lead: a soft flute (a 4-bit wavetable near a sine), with a gentle
 *     delayed vibrato, or a music-box bell for the dormant loop;
 *   - echo: the lead again, a dotted eighth late, quieter and a touch sharp;
 *   - harp: the chord as slow plucked broken chords;
 *   - bass: a smooth triangle, one or two notes a bar (eighths when stressed);
 *   - two pad voices that hold the chord's outer tones and glide between
 *     chords instead of re-attacking.
 *
 * The engine also runs a gentle one-pole lowpass (pg_music_options), so no
 * voice is buzzy. Nothing is sampled, loaded or allocated.
 *
 * The moods:
 *   - a growing day: F major, 76 bpm, lyrical;
 *   - night: A minor, 60 bpm, a lullaby;
 *   - dormant: C major with sevenths and a borrowed minor iv, 54 bpm;
 *   - stressed: E minor over a falling bass and a soft eighth-note pulse,
 *     80 bpm. It is the only cue that something is wrong while you are
 *     looking elsewhere, so it is uneasy but never harsh.
 */
#ifndef PG_MUSIC_H
#define PG_MUSIC_H

#include "chip_sequencer.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* The song for a pg_music_scene_id, or NULL for an id out of range. The
 * first call builds every song; the result is static and immutable after. */
const chipseq_song *pg_music_song(uint32_t scene);

/* The engine options every music player uses (sample rate, the lowpass).
 * The game and the tests both start from this, so what is measured is what
 * is heard. */
void pg_music_options(chipseq_options *options, uint32_t sample_rate);

/* Checks the score itself: every note in its voice's range, no lead note on
 * a strong beat a semitone above any tone of its chord or bass (the clash
 * that sounds like a wrong note), and no held note outliving its envelope.
 * Returns false with the first problem in err. */
bool pg_music_lint(char *err, size_t err_len);

/* Sequencer ticks to fade one loop out before the next one starts. */
#define PG_MUSIC_FADE_TICKS 36u

/* Seconds the game waits after asking for that fade before it starts the
 * next loop: the fade's length at the slowest loop's tick rate, rounded up. */
#define PG_MUSIC_SWITCH_SECONDS 1.7

/* What the game does with the loops: start the first scene at once, fade
 * the old loop out and start the new one when the scene changes, and keep
 * the engine's volume in step with the player's levels. */
typedef struct pg_music_player {
    uint32_t scene;              /* scene asked for; COUNT before the first */
    double switch_s;             /* > 0: fading out, then `scene` starts */
    float gain;                  /* last volume sent; < 0 means resend */
} pg_music_player;

void pg_music_player_init(pg_music_player *player);

/* One game step. `gain` is the sequencer's own level. Master and music
 * volumes belong to the audio bus, which scales the generator. */
void pg_music_player_step(pg_music_player *player, chipseq *seq,
                          uint32_t scene, float gain, double seconds);

/* The loop's base level, before the player's music and master volumes. */
#define PG_MUSIC_BASE_GAIN 0.38f

#endif /* PG_MUSIC_H */
