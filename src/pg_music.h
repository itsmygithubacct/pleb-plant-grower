/*
 * pg_music — four small loops for the four music scenes.
 *
 * Until 0.2, pg_music_scene() chose a mood and nothing ever played it. The
 * vendored chip-sequencer was linked but never called. It is called now.
 *
 * Each loop is eight bars, authored as a chord, a bass note and an
 * eighth-note melody per bar. They are expanded at start-up into
 * chip-sequencer patterns held in static storage: three voices (a soft
 * pulse lead, a triangle arpeggio and a triangle bass), with no samples, no
 * files and nothing allocated.
 *
 * The moods:
 *   - a growing day: C major, unhurried;
 *   - night: slower and sparse;
 *   - dormant: seventh chords, slow;
 *   - stressed: E minor with a restless bass, which is the only cue in the
 *     game that something is wrong while you are looking elsewhere.
 */
#ifndef PG_MUSIC_H
#define PG_MUSIC_H

#include "chip_sequencer.h"

#include <stdint.h>

/* The song for a pg_music_scene_id, or NULL for an id out of range. The
 * first call builds every song; the result is static and immutable after. */
const chipseq_song *pg_music_song(uint32_t scene);

/* The loop's base level, before the player's music and master volumes. */
#define PG_MUSIC_BASE_GAIN 0.38f

#endif /* PG_MUSIC_H */
