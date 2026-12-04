/*
 * pg_music — see pg_music.h.
 *
 * Original compositions for this game, written note by note here for 0.2.4:
 * diatonic progressions and melodies that do not quote or adapt any existing
 * tune. Provenance: docs/audio-provenance.json ("music").
 */
#include "pg_music.h"

#include "pg_audio.h"

#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#define PG_MUSIC_BARS 16u
#define PG_MUSIC_ROWS 16u            /* sixteenths in a bar of 4/4 */
#define PG_MUSIC_TICKS 6u            /* sequencer ticks per row */
#define PG_MUSIC_SONGS ((size_t)PG_MUSIC_SCENE_COUNT)
#define PG_MUSIC_TOTAL_ROWS (PG_MUSIC_BARS * PG_MUSIC_ROWS)
#define PG_MUSIC_MAX_PLUCKS 8u

enum {
    CH_LEAD = 0,
    CH_ECHO,
    CH_HARP,
    CH_BASS,
    CH_PAD_LOW,
    CH_PAD_HIGH,
    PG_MUSIC_CHANNELS
};

enum {
    INST_FLUTE = 0,
    INST_ECHO,
    INST_HARP,
    INST_BASS,
    INST_PAD,
    INST_BELL,
    PG_MUSIC_INSTRUMENTS
};

/* Melody and bass cells: a semitone offset from the tune's root, or one of
 * these. */
#define H  (-99)                     /* hold the previous note */
#define R  (-100)                    /* rest (the note is released) */

/* One harp note in the bar's broken chord. */
typedef struct pg_pluck {
    uint8_t row;                     /* 0..15 */
    uint8_t tone;                    /* index into the bar's chord */
    int8_t shift;                    /* semitones, usually 0 or 12 */
    uint8_t percent;                 /* of the tune's harp level */
} pg_pluck;

typedef struct pg_tune {
    const char *name;
    uint8_t bpm;
    uint8_t root;                    /* MIDI tonic every offset counts from */
    uint8_t lead_inst;
    uint8_t lead_vol, echo_vol, harp_vol, bass_vol, pad_vol;
    uint8_t echo_rows;               /* echo delay in rows; 0 = none */
    uint16_t bass_rows;              /* bit r set: the bass strikes on row r */
    uint8_t pluck_count;
    pg_pluck plucks[PG_MUSIC_MAX_PLUCKS];
    int8_t chord[PG_MUSIC_BARS][3];  /* low to high, from root */
    int8_t bass[PG_MUSIC_BARS][2];   /* first and second half of the bar */
    int8_t melody[PG_MUSIC_BARS * 8u];  /* eighth notes, from root */
} pg_tune;

/* Bit masks for bass_rows. */
#define ROWS_ONE    0x0001u          /* row 0 */
#define ROWS_TWO    0x0101u          /* rows 0 and 8 */
#define ROWS_EIGHTS 0x5555u          /* every even row */

static const pg_tune PG_TUNES[PG_MUSIC_SONGS] = {
    /* PG_MUSIC_GROWING_DAY: F major. Two phrases that rise and settle, then
     * a middle that leans on the relative minor and comes home by C. */
    {
        "growing-day", 76u, 65u, INST_FLUTE, 44u, 20u, 30u, 40u, 15u, 3u,
        ROWS_TWO, 6u,
        { {0u, 0u, 0, 100u}, {4u, 1u, 0, 80u}, {6u, 2u, 0, 70u},
          {8u, 0u, 12, 80u}, {12u, 2u, 0, 72u}, {14u, 1u, 0, 60u} },
        { {-8, -5, 0}, {-8, -3, 0}, {-7, -3, 0}, {-10, -5, -1},
          {-8, -5, 0}, {-8, -5, -1}, {-7, -3, 0}, {-10, -5, -1},
          {-8, -3, 0}, {-7, -3, 0}, {-8, -5, 0}, {-10, -5, -1},
          {-8, -3, 0}, {-7, -3, 0}, {-10, -5, -1}, {-8, -5, 0} },
        { {-24, -17}, {-27, -20}, {-19, -24}, {-29, -22},
          {-24, -17}, {-20, -25}, {-19, -24}, {-29, -22},
          {-27, -20}, {-19, -24}, {-24, -20}, {-29, -22},
          {-27, -20}, {-19, -24}, {-29, -22}, {-24, H} },
        {  4, H, H,  7, 12, H, H, H,
          11, H,  9, H,  4, H, H, H,
           5, H, H,  7,  9, H, 12, H,
          11, H, H, H,  7, H, R, R,
          12, H, H, 14, 12, H,  9, H,
           7, H, H, H,  4, H,  7, H,
           9, H,  7, H,  5, H,  4, H,
           2, H, H, H, H, H, R, R,
           R, R,  4, H,  9, H, 11, H,
          12, H, H, H,  9, H, H, H,
           7, H, H,  4,  7, H, H, H,
           2, H,  4, H,  5, H,  2, H,
           4, H, H, H,  9, H, H, 12,
          12, H, H, H,  9, H,  7, H,
           9, H, H, H, 11, H, H, H,
          12, H, H, H, H, H, R, R }
    },
    /* PG_MUSIC_NIGHT: A minor, a lullaby. Long notes over a slow rocking
     * harp; the second half answers the first an octave higher. */
    {
        "night", 60u, 69u, INST_FLUTE, 40u, 18u, 28u, 40u, 15u, 3u,
        ROWS_ONE, 6u,
        { {0u, 0u, 0, 100u}, {2u, 1u, 0, 75u}, {4u, 2u, 0, 75u},
          {6u, 0u, 12, 70u}, {8u, 2u, 0, 65u}, {10u, 1u, 0, 60u} },
        { {-12, -9, -5}, {-16, -12, -5}, {-9, -5, -2}, {-10, -7, -2},
          {-12, -9, -5}, {-16, -12, -5}, {-12, -7, -4}, {-12, -10, -5},
          {-16, -12, -5}, {-9, -5, -2}, {-10, -7, -2}, {-12, -9, -5},
          {-16, -12, -5}, {-9, -5, -2}, {-12, -7, -4}, {-12, -9, -5} },
        { {-24, H}, {-28, H}, {-21, H}, {-26, H},
          {-24, H}, {-28, H}, {-31, H}, {-29, H},
          {-28, H}, {-21, H}, {-26, H}, {-24, H},
          {-28, H}, {-21, H}, {-31, H}, {-24, H} },
        {  7, H, H, H, H, H,  5,  3,
           3, H, H, H,  0, H, H, H,
           7, H, H, H, 10, H, H, H,
           5, H, H, H, H, H, R, R,
           7, H, H, H, 12, H, H, H,
          10, H, H, H,  7, H, H, H,
           8, H, H, H,  7, H,  5, H,
           2, H, H, H, H, H, R, R,
           R, R,  3, H,  7, H, 12, H,
          10, H, H, H,  7, H, H, H,
           5, H, H, H,  2, H, H, H,
           3, H, H, H, H, H, R, R,
          12, H, H, H, 10, H,  7, H,
           7, H, H, H,  3, H, H, H,
           5, H, H, H,  3, H,  2, H,
           0, H, H, H, H, H, R, R }
    },
    /* PG_MUSIC_DORMANT: C major sevenths with a borrowed F minor, on a
     * music-box bell. Winter: slow, warm, a little wistful. */
    {
        "dormant", 54u, 60u, INST_BELL, 48u, 19u, 24u, 38u, 17u, 6u,
        ROWS_ONE, 3u,
        { {0u, 0u, 12, 100u}, {6u, 1u, 12, 80u}, {12u, 2u, 12, 70u} },
        { {-8, -5, -1}, {-5, -1, 2}, {-7, -3, 4}, {-4, 0, 2},
          {-8, -5, -1}, {-3, 0, 4}, {-7, -3, 0}, {-7, 0, 2},
          {-7, -3, 4}, {-5, -1, 2}, {-7, -3, 0}, {-8, -5, -1},
          {-7, -3, 4}, {-7, -4, 0}, {-7, 0, 2}, {-8, -5, 0} },
        { {-24, H}, {-20, H}, {-19, H}, {-19, H},
          {-24, H}, {-15, H}, {-22, H}, {-17, H},
          {-19, H}, {-20, H}, {-22, H}, {-24, H},
          {-19, H}, {-19, H}, {-17, H}, {-24, H} },
        {  4, H,  7, H, 11, H, H, H,
          14, H, H, H, 11, H, H, H,
          12, H, H, H,  9, H, H, H,
           8, H, H, H, H, H, R, R,
           7, H, H, H,  4, H,  7, H,
          12, H, H, H, H, H, 11, H,
           9, H, H, H,  5, H, H, H,
           7, H, H, H, H, H, R, R,
           R, R,  9, H, 12, H, 16, H,
          14, H, H, H, 11, H, H, H,
          12, H, H, H,  9, H,  5, H,
           4, H, H, H, H, H, R, R,
           9, H, H, H, 12, H, H, H,
          12, H, H, H,  8, H, H, H,
           5, H, H, H,  2, H, H, H,
           0, H, H, H, H, H, R, R }
    },
    /* PG_MUSIC_STRESSED: E minor over a bass that keeps falling (E, D, C#,
     * C) and a soft eighth-note pulse that will not settle. */
    {
        "stressed", 80u, 64u, INST_FLUTE, 45u, 15u, 29u, 34u, 15u, 3u,
        ROWS_EIGHTS, 5u,
        { {0u, 0u, 0, 100u}, {3u, 2u, 0, 80u}, {6u, 1u, 0, 75u},
          {10u, 2u, 0, 70u}, {12u, 0u, 12, 65u} },
        { {-12, -9, -5}, {-12, -9, -5}, {-12, -9, -3}, {-12, -9, -4},
          {-12, -7, -4}, {-12, -9, -5}, {-12, -10, -5}, {-10, -7, -1},
          {-12, -9, -4}, {-12, -7, -4}, {-12, -9, -5}, {-12, -9, -5},
          {-12, -9, -4}, {-12, -7, -4}, {-12, -10, -5}, {-10, -7, -1} },
        { {-24, H}, {-26, H}, {-27, H}, {-28, H},
          {-19, H}, {-21, H}, {-17, H}, {-17, H},
          {-28, H}, {-19, H}, {-21, H}, {-26, H},
          {-28, H}, {-19, H}, {-17, H}, {-17, -19} },
        { 12, H, 10,  7, H, H, R, R,
           R, R,  7, H,  5, H,  3, H,
           3, H, H, H,  0, H, R, R,
           R, R,  3, H,  5, H,  7, H,
           8, H, H, H,  7, H,  5, H,
           3, H, H, H, H, H, R, R,
           R, R,  2, H,  5, H,  7, H,
          -1, H, H, H,  2, H, R, R,
          12, H, H, H, 10, H,  8, H,
           8, H,  7, H,  5, H, H, H,
           7, H, H, H,  3, H,  0, H,
           2, H, H, H, R, R, R, R,
           R, R,  3, H,  5, H,  7, H,
           8, H, H, H, 12, H, H, H,
           7, H, H, H,  5, H, H, H,
           2, H, H, H, -1, H, R, R }
    }
};

/* ---- voice ranges (MIDI), checked by pg_music_lint ----------------------- */

#define LEAD_LOW 60
#define LEAD_HIGH 84
#define CHORD_LOW 48
#define CHORD_HIGH 72
#define BASS_LOW 33
#define BASS_HIGH 50

/* ---- instruments --------------------------------------------------------- */

/* Four-bit wavetables: a sine, a flute (a little second and third harmonic)
 * and a warm pad (a little third). */
static const uint8_t WAVE_SINE[CHIPSEQ_WAVETABLE_LEN] = {
    8, 9, 10, 12, 13, 14, 14, 15, 15, 15, 14, 14, 13, 12, 10, 9,
    8, 6, 5, 3, 2, 1, 1, 0, 0, 0, 1, 1, 2, 3, 5, 6
};
static const uint8_t WAVE_FLUTE[CHIPSEQ_WAVETABLE_LEN] = {
    8, 10, 12, 13, 14, 15, 15, 15, 14, 14, 13, 12, 12, 11, 10, 9,
    8, 6, 5, 4, 3, 3, 2, 1, 1, 0, 0, 0, 1, 2, 3, 5
};
static const uint8_t WAVE_WARM[CHIPSEQ_WAVETABLE_LEN] = {
    8, 10, 12, 13, 14, 15, 15, 15, 15, 14, 14, 14, 13, 12, 11, 9,
    8, 6, 4, 3, 2, 1, 1, 1, 0, 0, 0, 0, 1, 2, 3, 5
};

/* Envelopes are built at start-up from a few numbers (build_envelope), held
 * here. Every held note must end before ENV_HOLD ticks: pg_music_lint checks
 * it, because past that point an envelope falls into its release tail. */
#define ENV_HOLD 180u
#define ENV_CAP CHIPSEQ_SEQ_LEN_MAX

static int8_t ENV_FLUTE_V[ENV_CAP], ENV_HARP_V[ENV_CAP], ENV_BASS_V[ENV_CAP],
              ENV_PAD_V[ENV_CAP], ENV_BELL_V[ENV_CAP];
static chipseq_seq SEQ_FLUTE, SEQ_HARP, SEQ_BASS, SEQ_PAD, SEQ_BELL;

/* A slow, shallow vibrato in 1/16 semitones (about 12 cents), after a
 * half-second of straight tone. */
static const int8_t VIBRATO_V[] = {
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 1, 1, 2, 2, 2, 1, 1, 0, -1, -1, -2, -2, -2, -1, -1
};
static const chipseq_seq SEQ_VIBRATO = {
    VIBRATO_V, (uint16_t)sizeof VIBRATO_V, 16, CHIPSEQ_SEQ_NO_RELEASE
};

static chipseq_instrument PG_INSTRUMENTS[PG_MUSIC_INSTRUMENTS];

/* attack: ticks to reach peak; decay: per-tick keep in 1/256 toward floor;
 * hold: the index the release starts at (0 = no release, the envelope just
 * decays to floor and stays); release: ticks from floor to silence. */
static void build_envelope(chipseq_seq *seq, int8_t *values,
                           unsigned attack, int peak, unsigned decay,
                           int floor, unsigned hold, unsigned release)
{
    unsigned length = 0u;
    int32_t excess = (peak - floor) * 256;
    unsigned index;

    for (index = 1u; index <= attack; ++index) {
        values[length++] = (int8_t)((peak * (int)index) / (int)attack);
    }
    while (length < (hold > 0u ? hold : ENV_CAP)) {
        excess = (excess * (int32_t)decay) / 256;
        values[length++] = (int8_t)(floor + (excess + 128) / 256);
        if (hold == 0u && excess < 128) break;
    }
    if (hold > 0u) {
        for (index = 1u; index <= release; ++index) {
            values[length++] = (int8_t)(floor - (floor * (int)index) /
                                                (int)release);
        }
    }
    seq->values = values;
    seq->length = (uint16_t)length;
    seq->loop = CHIPSEQ_SEQ_NO_LOOP;
    seq->release = hold > 0u ? (int16_t)hold : CHIPSEQ_SEQ_NO_RELEASE;
}

static void build_instruments(void)
{
    chipseq_instrument *in = PG_INSTRUMENTS;

    /* Breathy onset, a slight settle, a held tone, a short release. */
    build_envelope(&SEQ_FLUTE, ENV_FLUTE_V, 4u, 56, 244u, 42, ENV_HOLD, 9u);
    /* A pluck that rings for about two seconds. */
    build_envelope(&SEQ_HARP, ENV_HARP_V, 1u, 60, 238u, 0, 0u, 0u);
    /* A rounded bass that settles to a held body. */
    build_envelope(&SEQ_BASS, ENV_BASS_V, 2u, 58, 246u, 34, ENV_HOLD, 8u);
    /* A swell over a second or so, then held. */
    build_envelope(&SEQ_PAD, ENV_PAD_V, 36u, 48, 256u, 48, 0u, 0u);
    /* A struck bell: a bright start that decays to a soft ring. */
    build_envelope(&SEQ_BELL, ENV_BELL_V, 1u, 60, 247u, 16, ENV_HOLD, 12u);

    memset(PG_INSTRUMENTS, 0, sizeof PG_INSTRUMENTS);
    in[INST_FLUTE].name = "flute";
    in[INST_FLUTE].wave = CHIPSEQ_WAVE_WAVETABLE;
    in[INST_FLUTE].wavetable = WAVE_FLUTE;
    in[INST_FLUTE].vol_seq = &SEQ_FLUTE;
    in[INST_FLUTE].pitch_seq = &SEQ_VIBRATO;

    in[INST_ECHO] = in[INST_FLUTE];
    in[INST_ECHO].name = "echo";
    in[INST_ECHO].finetune = 2;      /* an eighth of a semitone: chorus */

    in[INST_HARP].name = "harp";
    in[INST_HARP].wave = CHIPSEQ_WAVE_WAVETABLE;
    in[INST_HARP].wavetable = WAVE_SINE;
    in[INST_HARP].vol_seq = &SEQ_HARP;

    in[INST_BASS].name = "bass";
    in[INST_BASS].wave = CHIPSEQ_WAVE_TRIANGLE;
    in[INST_BASS].vol_seq = &SEQ_BASS;

    in[INST_PAD].name = "pad";
    in[INST_PAD].wave = CHIPSEQ_WAVE_WAVETABLE;
    in[INST_PAD].wavetable = WAVE_WARM;
    in[INST_PAD].vol_seq = &SEQ_PAD;

    in[INST_BELL].name = "bell";
    in[INST_BELL].wave = CHIPSEQ_WAVE_WAVETABLE;
    in[INST_BELL].wavetable = WAVE_SINE;
    in[INST_BELL].vol_seq = &SEQ_BELL;
}

/* ---- the built songs ---------------------------------------------------- */

static chipseq_cell PG_CELLS[PG_MUSIC_SONGS]
                            [PG_MUSIC_TOTAL_ROWS * PG_MUSIC_CHANNELS];
static chipseq_pattern PG_PATTERNS[PG_MUSIC_SONGS][PG_MUSIC_BARS];
static chipseq_song PG_SONGS[PG_MUSIC_SONGS];
static const uint8_t PG_ORDER[PG_MUSIC_BARS] = {
    0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15
};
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

/* The lead's event on a global row: a note (>= 0), H for nothing new, or R
 * for a release. Odd rows are always H: the melody is in eighths. */
static int lead_event(const pg_tune *tune, size_t global_row)
{
    int8_t m;
    if ((global_row & 1u) != 0u) return H;
    m = tune->melody[global_row / 2u];
    if (m == H || m == R) return m;
    return (int)tune->root + m;
}

static int bass_note(const pg_tune *tune, size_t bar, size_t row)
{
    int8_t b = tune->bass[bar][row >= 8u ? 1 : 0];
    if (b == H) b = tune->bass[bar][0];
    return (int)tune->root + b;
}

static uint8_t scaled(uint8_t level, uint8_t percent)
{
    return (uint8_t)(((unsigned)level * percent + 50u) / 100u);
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
            size_t global = bar * PG_MUSIC_ROWS + row;
            size_t channel;
            int event;
            uint8_t p;

            for (channel = 0u; channel < PG_MUSIC_CHANNELS; ++channel) {
                line[channel] = empty_cell(CHIPSEQ_NOTE_NONE);
            }
            /* Lead, and the echo reading the lead a few rows back (across
             * the loop point too, so the seam is as smooth as the rest). */
            event = lead_event(tune, global);
            if (event == R) {
                line[CH_LEAD] = empty_cell(CHIPSEQ_NOTE_OFF);
            } else if (event != H) {
                line[CH_LEAD] = note_cell(event, tune->lead_inst,
                                          tune->lead_vol);
            }
            if (tune->echo_rows > 0u) {
                size_t back = (global + PG_MUSIC_TOTAL_ROWS -
                               tune->echo_rows) % PG_MUSIC_TOTAL_ROWS;
                event = lead_event(tune, back);
                if (event == R) {
                    line[CH_ECHO] = empty_cell(CHIPSEQ_NOTE_OFF);
                } else if (event != H) {
                    line[CH_ECHO] = note_cell(event, INST_ECHO,
                                              tune->echo_vol);
                }
            }
            /* Harp: the bar's broken chord. */
            for (p = 0u; p < tune->pluck_count; ++p) {
                const pg_pluck *pluck = &tune->plucks[p];
                if (pluck->row != row) continue;
                line[CH_HARP] = note_cell((int)tune->root +
                                          tune->chord[bar][pluck->tone] +
                                          pluck->shift,
                                          INST_HARP,
                                          scaled(tune->harp_vol,
                                                 pluck->percent));
            }
            /* Bass: full on the downbeat, softer after it. */
            if ((tune->bass_rows & (1u << row)) != 0u) {
                line[CH_BASS] = note_cell(bass_note(tune, bar, row),
                                          INST_BASS,
                                          row == 0u ? tune->bass_vol
                                                    : scaled(tune->bass_vol,
                                                             row == 8u ? 85u
                                                                       : 70u));
            }
            /* Pads: the chord's outer tones, gliding into each new bar so
             * they never re-attack. A silent voice (the first bar of the
             * first pass) triggers normally. */
            if (row == 0u) {
                line[CH_PAD_LOW] = note_cell((int)tune->root +
                                             tune->chord[bar][0],
                                             INST_PAD, tune->pad_vol);
                line[CH_PAD_LOW].fx = (uint8_t)CHIPSEQ_FX_TONE_PORTA;
                line[CH_PAD_LOW].fxp = 24u;
                line[CH_PAD_HIGH] = note_cell((int)tune->root +
                                              tune->chord[bar][2],
                                              INST_PAD, tune->pad_vol);
                line[CH_PAD_HIGH].fx = (uint8_t)CHIPSEQ_FX_TONE_PORTA;
                line[CH_PAD_HIGH].fxp = 24u;
            }
        }
        PG_PATTERNS[index][bar].cells = pattern;
        PG_PATTERNS[index][bar].rows = (uint16_t)PG_MUSIC_ROWS;
    }
    memset(&PG_SONGS[index], 0, sizeof PG_SONGS[index]);
    PG_SONGS[index].name = tune->name;
    PG_SONGS[index].instruments = PG_INSTRUMENTS;
    PG_SONGS[index].instrument_count = (uint16_t)PG_MUSIC_INSTRUMENTS;
    PG_SONGS[index].patterns = PG_PATTERNS[index];
    PG_SONGS[index].pattern_count = (uint16_t)PG_MUSIC_BARS;
    PG_SONGS[index].order = PG_ORDER;
    PG_SONGS[index].order_length = (uint16_t)PG_MUSIC_BARS;
    PG_SONGS[index].loop_order = 0u;
    PG_SONGS[index].channels = (uint8_t)PG_MUSIC_CHANNELS;
    PG_SONGS[index].rows_per_beat = 4u;
    PG_SONGS[index].ticks_per_row = (uint8_t)PG_MUSIC_TICKS;
    PG_SONGS[index].bpm_q8 = CHIPSEQ_BPM(tune->bpm);
}

static void build_all(void)
{
    size_t index;
    if (PG_BUILT) return;
    build_instruments();
    for (index = 0u; index < PG_MUSIC_SONGS; ++index) build_song(index);
    PG_BUILT = true;
}

const chipseq_song *pg_music_song(uint32_t scene)
{
    build_all();
    if (scene >= (uint32_t)PG_MUSIC_SONGS) return NULL;
    return &PG_SONGS[scene];
}

void pg_music_options(chipseq_options *options, uint32_t sample_rate)
{
    chipseq_options_init(options);
    options->sample_rate = sample_rate;
    /* About 3 kHz at 44.1 kHz: takes the 4-bit edge off every voice. */
    options->lowpass = 24000u;
}

/* ---- the player ---------------------------------------------------------- */

void pg_music_player_init(pg_music_player *player)
{
    player->scene = (uint32_t)PG_MUSIC_SCENE_COUNT;
    player->switch_s = 0.0;
    player->gain = -1.0f;
}

static void player_start(pg_music_player *player, chipseq *seq)
{
    const chipseq_song *song = pg_music_song(player->scene);
    char error[96];
    if (song == NULL) return;
    (void)chipseq_music_play(seq, song, true, error, sizeof error);
    /* chipseq_music_play resets the loop's volume to full. Until 0.2.4 the
     * game re-sent its volume only when the player's levels moved, so every
     * loop after the first change of mood played about 12 dB too loud. */
    player->gain = -1.0f;
}

void pg_music_player_step(pg_music_player *player, chipseq *seq,
                          uint32_t scene, float gain, double seconds)
{
    if (player == NULL || seq == NULL) return;
    if (scene != player->scene && scene < (uint32_t)PG_MUSIC_SCENE_COUNT) {
        bool first = player->scene >= (uint32_t)PG_MUSIC_SCENE_COUNT;
        player->scene = scene;
        if (first) {
            player_start(player, seq);
        } else {
            /* A change of mood fades the old loop out and then starts the
             * new one, rather than cutting it off mid-phrase. A second
             * change during the fade only retargets it. */
            if (player->switch_s <= 0.0) {
                (void)chipseq_music_stop(seq, PG_MUSIC_FADE_TICKS);
            }
            player->switch_s = PG_MUSIC_SWITCH_SECONDS;
        }
    } else if (player->switch_s > 0.0) {
        player->switch_s -= seconds;
        if (player->switch_s <= 0.0) {
            player->switch_s = 0.0;
            player_start(player, seq);
        }
    }
    if (gain != player->gain) {
        player->gain = gain;
        (void)chipseq_music_set_volume(seq, gain);
    }
}

/* ---- the score lint ------------------------------------------------------ */

static bool in_range(int note, int low, int high)
{
    return note >= low && note <= high;
}

static int pitch_class_gap(int upper, int lower)
{
    int gap = (upper - lower) % 12;
    return gap < 0 ? gap + 12 : gap;
}

bool pg_music_lint(char *err, size_t err_len)
{
    size_t index;

    if (err != NULL && err_len > 0u) err[0] = '\0';
    for (index = 0u; index < PG_MUSIC_SONGS; ++index) {
        const pg_tune *tune = &PG_TUNES[index];
        size_t bar;
        size_t held = 0u;            /* eighths the current lead note lasts */
        bool sounding = false;

        for (bar = 0u; bar < PG_MUSIC_BARS; ++bar) {
            size_t eighth;
            int tone;
            for (tone = 0; tone < 3; ++tone) {
                int note = (int)tune->root + tune->chord[bar][tone];
                if (!in_range(note, CHORD_LOW, CHORD_HIGH)) {
                    (void)snprintf(err, err_len, "%s bar %zu: chord tone %d "
                                   "out of range", tune->name, bar + 1u,
                                   note);
                    return false;
                }
            }
            for (tone = 0; tone < 2; ++tone) {
                int note = bass_note(tune, bar, tone == 0 ? 0u : 8u);
                if (!in_range(note, BASS_LOW, BASS_HIGH)) {
                    (void)snprintf(err, err_len, "%s bar %zu: bass %d out of "
                                   "range", tune->name, bar + 1u, note);
                    return false;
                }
            }
            for (eighth = 0u; eighth < 8u; ++eighth) {
                int8_t m = tune->melody[bar * 8u + eighth];
                int note;
                if (m == H) {
                    if (sounding) held += 1u;
                    continue;
                }
                if (sounding && held * 2u * PG_MUSIC_TICKS >= ENV_HOLD) {
                    (void)snprintf(err, err_len, "%s bar %zu: a lead note "
                                   "outlives its envelope", tune->name,
                                   bar + 1u);
                    return false;
                }
                sounding = m != R;
                held = 1u;
                if (m == R) continue;
                note = (int)tune->root + m;
                if (!in_range(note, LEAD_LOW, LEAD_HIGH)) {
                    (void)snprintf(err, err_len, "%s bar %zu: lead %d out of "
                                   "range", tune->name, bar + 1u, note);
                    return false;
                }
                /* Beats one and three: the lead must not sit a semitone
                 * (or a minor ninth) above anything under it. */
                if (eighth == 0u || eighth == 4u) {
                    int under[4];
                    int u;
                    under[0] = (int)tune->root + tune->chord[bar][0];
                    under[1] = (int)tune->root + tune->chord[bar][1];
                    under[2] = (int)tune->root + tune->chord[bar][2];
                    under[3] = bass_note(tune, bar, eighth * 2u);
                    for (u = 0; u < 4; ++u) {
                        if (pitch_class_gap(note, under[u]) == 1) {
                            (void)snprintf(err, err_len, "%s bar %zu beat "
                                           "%zu: lead %d clashes with %d",
                                           tune->name, bar + 1u,
                                           eighth / 2u + 1u, note, under[u]);
                            return false;
                        }
                    }
                }
            }
        }
        /* A loop that opened on a hold would start the first pass silent. */
        if (tune->melody[0] == H) {
            (void)snprintf(err, err_len, "%s: the loop opens on a hold",
                           tune->name);
            return false;
        }
    }
    return true;
}
