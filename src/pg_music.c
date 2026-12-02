/*
 * pg_music — see pg_music.h.
 *
 * Original compositions for this game: simple diatonic progressions and
 * melodies written note by note here. They do not quote or adapt any
 * existing tune.
 */
#include "pg_music.h"

#include "pg_audio.h"

#include <stdbool.h>
#include <string.h>

#define PG_MUSIC_BARS 8u
#define PG_MUSIC_ROWS 16u            /* sixteenths in a bar of 4/4 */
#define PG_MUSIC_CHANNELS 3u
#define PG_MUSIC_SONGS ((size_t)PG_MUSIC_SCENE_COUNT)

/* Melody cells: a semitone offset from the tune's melody root, or one of
 * these. */
#define H  (-99)                     /* hold the previous note */
#define R  (-100)                    /* rest */

typedef struct pg_tune {
    const char *name;
    uint8_t bpm;
    uint8_t root;                    /* MIDI note the offsets count from */
    uint8_t arp_every;               /* rows between arpeggio notes */
    uint8_t bass_every;              /* rows between bass notes */
    int8_t chord[PG_MUSIC_BARS][3];  /* arpeggio tones, from root */
    int8_t bass[PG_MUSIC_BARS];      /* from root */
    int8_t melody[PG_MUSIC_BARS * 8u];  /* eighth notes, from root + 12 */
} pg_tune;

static const pg_tune PG_TUNES[PG_MUSIC_SONGS] = {
    /* PG_MUSIC_GROWING_DAY: C major, I-vi-IV-V twice. */
    {
        "growing-day", 96u, 60u, 1u, 8u,
        { {0, 4, 7}, {-3, 0, 4}, {-7, -3, 0}, {-5, -1, 2},
          {0, 4, 7}, {-3, 0, 4}, {-7, -3, 0}, {-5, -1, 2} },
        { -24, -27, -19, -17, -24, -27, -19, -17 },
        {  4, H,  7, H,  4,  2,  0, H,
           0, H,  4, H,  9, H,  7, H,
           9, H,  7,  5,  4, H,  0, H,
           2, H, H, -1,  2, H, R, R,
           4, H,  7, H, 12, H,  7, H,
           9, H,  7,  4,  2, H,  0, H,
           5, H,  9, H,  7, H,  4, H,
           2, H, H, H, R, R, R, R }
    },
    /* PG_MUSIC_NIGHT: A minor, i-VI-III-VII, slow and sparse. */
    {
        "night", 72u, 57u, 2u, 16u,
        { {0, 3, 7}, {-4, 0, 3}, {3, 7, 10}, {-2, 2, 5},
          {0, 3, 7}, {-4, 0, 3}, {3, 7, 10}, {-2, 2, 5} },
        { -24, -28, -21, -26, -24, -28, -21, -26 },
        {  7, H, H, H,  3, H, H, H,
           0, H, H, H, R, R, R, R,
           3, H,  7, H, 10, H, H, H,
           5, H, H, H, R, R, R, R,
           7, H, H, H, 12, H, 10, H,
           7, H, H, H, R, R, R, R,
           3, H,  5, H,  7, H,  3, H,
           2, H, H, H, R, R, R, R }
    },
    /* PG_MUSIC_DORMANT: ii-V-I-vi in C, slowest of all. */
    {
        "dormant", 60u, 60u, 2u, 16u,
        { {2, 5, 9}, {-5, -1, 2}, {0, 4, 7}, {-3, 0, 4},
          {2, 5, 9}, {-5, -1, 2}, {0, 4, 7}, {-3, 0, 4} },
        { -22, -17, -24, -27, -22, -17, -24, -27 },
        {  9, H, H, H,  5, H, H, H,
           7, H, H, H,  2, H, H, H,
           4, H, H, H,  7, H, H, H,
           0, H, H, H, R, R, R, R,
           5, H,  9, H, 12, H, H, H,
          11, H, H, H,  7, H, H, H,
          12, H, H, H,  7, H,  4, H,
           4, H, H, H, R, R, R, R }
    },
    /* PG_MUSIC_STRESSED: E minor, i-VI-iv-V, a bass that will not settle. */
    {
        "stressed", 84u, 64u, 1u, 2u,
        { {0, 3, 7}, {-4, 0, 3}, {-7, -4, 0}, {-5, -1, 2},
          {0, 3, 7}, {-4, 0, 3}, {-7, -4, 0}, {-5, -1, 2} },
        { -24, -28, -31, -29, -24, -28, -31, -29 },
        {  7, H,  3, H,  0, H,  3, H,
           3, H,  0, H, -4, H,  0, H,
           0, H, -4, H,  5, H,  3, H,
          -1, H,  2, H,  7, H, H, H,
           7, H, 10, H,  7, H,  3, H,
           3, H,  0, H,  3, H,  7, H,
           5, H,  3, H,  0, H, -4, H,
          -1, H, H, H, R, R, R, R }
    }
};

/* ---- instruments --------------------------------------------------------- */

static const int8_t ENV_LEAD[] = {
    30, 44, 42, 40, 38, 36, 34, 32, 30, 28, 26, 24, 22, 21, 20, 19, 18, 17,
    16, 15, 14, 13, 12
};
static const int8_t ENV_ARP[] = {
    36, 30, 24, 19, 15, 12, 9, 7, 5, 4, 3, 2, 1, 0
};
static const int8_t ENV_BASS[] = {
    52, 50, 48, 46, 44, 42, 40, 38, 37, 36, 35, 34, 33, 32, 31, 30
};
static const chipseq_seq SEQ_LEAD = {
    ENV_LEAD, (uint16_t)sizeof ENV_LEAD, CHIPSEQ_SEQ_NO_LOOP,
    CHIPSEQ_SEQ_NO_RELEASE
};
static const chipseq_seq SEQ_ARP = {
    ENV_ARP, (uint16_t)sizeof ENV_ARP, CHIPSEQ_SEQ_NO_LOOP,
    CHIPSEQ_SEQ_NO_RELEASE
};
static const chipseq_seq SEQ_BASS = {
    ENV_BASS, (uint16_t)sizeof ENV_BASS, CHIPSEQ_SEQ_NO_LOOP,
    CHIPSEQ_SEQ_NO_RELEASE
};

static const chipseq_instrument PG_INSTRUMENTS[3] = {
    { .name = "lead", .wave = CHIPSEQ_WAVE_PULSE, .duty = CHIPSEQ_DUTY_25,
      .vol_seq = &SEQ_LEAD, .vib_speed = 4u, .vib_depth = 2u,
      .vib_delay = 10u },
    { .name = "arp", .wave = CHIPSEQ_WAVE_TRIANGLE, .vol_seq = &SEQ_ARP },
    { .name = "bass", .wave = CHIPSEQ_WAVE_TRIANGLE, .tri_steps = 32u,
      .vol_seq = &SEQ_BASS }
};

/* ---- the built songs ---------------------------------------------------- */

static chipseq_cell PG_CELLS[PG_MUSIC_SONGS]
                            [PG_MUSIC_BARS * PG_MUSIC_ROWS * PG_MUSIC_CHANNELS];
static chipseq_pattern PG_PATTERNS[PG_MUSIC_SONGS][PG_MUSIC_BARS];
static chipseq_song PG_SONGS[PG_MUSIC_SONGS];
static const uint8_t PG_ORDER[PG_MUSIC_BARS] = {0, 1, 2, 3, 4, 5, 6, 7};
static bool PG_BUILT;

static chipseq_cell note_cell(int note, uint8_t inst, uint8_t vol)
{
    chipseq_cell cell;
    if (note < 0) note = 0;
    if (note > 127) note = 127;
    cell.note = (uint8_t)note;
    cell.inst = inst;
    cell.vol = vol;
    cell.fx = (uint8_t)CHIPSEQ_FX_NONE;
    cell.fxp = 0u;
    return cell;
}

static chipseq_cell empty_cell(uint8_t note)
{
    chipseq_cell cell;
    cell.note = note;
    cell.inst = 0u;
    cell.vol = CHIPSEQ_VOL_NONE;
    cell.fx = (uint8_t)CHIPSEQ_FX_NONE;
    cell.fxp = 0u;
    return cell;
}

static void build_song(size_t index)
{
    const pg_tune *tune = &PG_TUNES[index];
    chipseq_cell *cells = PG_CELLS[index];
    size_t bar;

    for (bar = 0u; bar < PG_MUSIC_BARS; ++bar) {
        chipseq_cell *pattern = cells + bar * PG_MUSIC_ROWS * PG_MUSIC_CHANNELS;
        size_t row;
        for (row = 0u; row < PG_MUSIC_ROWS; ++row) {
            chipseq_cell *line = pattern + row * PG_MUSIC_CHANNELS;
            /* Lead: one melody cell per eighth, on the even rows. */
            line[0] = empty_cell(CHIPSEQ_NOTE_NONE);
            if ((row & 1u) == 0u) {
                int8_t m = tune->melody[bar * 8u + row / 2u];
                if (m == R) {
                    line[0] = empty_cell(CHIPSEQ_NOTE_CUT);
                } else if (m != H) {
                    line[0] = note_cell((int)tune->root + 12 + m, 0u, 40u);
                }
            }
            /* Arpeggio: the chord's tones up and back down. */
            line[1] = empty_cell(CHIPSEQ_NOTE_NONE);
            if ((row % tune->arp_every) == 0u) {
                static const uint8_t WALK[4] = {0u, 1u, 2u, 1u};
                size_t step = (row / tune->arp_every) % 4u;
                line[1] = note_cell((int)tune->root +
                                    tune->chord[bar][WALK[step]],
                                    1u, 26u);
            }
            /* Bass. */
            line[2] = empty_cell(CHIPSEQ_NOTE_NONE);
            if ((row % tune->bass_every) == 0u) {
                line[2] = note_cell((int)tune->root + tune->bass[bar], 2u,
                                    tune->bass_every <= 2u ? 34u : 44u);
            }
        }
        PG_PATTERNS[index][bar].cells = pattern;
        PG_PATTERNS[index][bar].rows = (uint16_t)PG_MUSIC_ROWS;
    }
    memset(&PG_SONGS[index], 0, sizeof PG_SONGS[index]);
    PG_SONGS[index].name = tune->name;
    PG_SONGS[index].instruments = PG_INSTRUMENTS;
    PG_SONGS[index].instrument_count = 3u;
    PG_SONGS[index].patterns = PG_PATTERNS[index];
    PG_SONGS[index].pattern_count = (uint16_t)PG_MUSIC_BARS;
    PG_SONGS[index].order = PG_ORDER;
    PG_SONGS[index].order_length = (uint16_t)PG_MUSIC_BARS;
    PG_SONGS[index].loop_order = 0u;
    PG_SONGS[index].channels = (uint8_t)PG_MUSIC_CHANNELS;
    PG_SONGS[index].rows_per_beat = 4u;
    PG_SONGS[index].ticks_per_row = 6u;
    PG_SONGS[index].bpm_q8 = CHIPSEQ_BPM(tune->bpm);
}

const chipseq_song *pg_music_song(uint32_t scene)
{
    if (!PG_BUILT) {
        size_t index;
        for (index = 0u; index < PG_MUSIC_SONGS; ++index) build_song(index);
        PG_BUILT = true;
    }
    if (scene >= (uint32_t)PG_MUSIC_SONGS) return NULL;
    return &PG_SONGS[scene];
}
