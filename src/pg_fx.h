/*
 * pg_fx — juice, and the notebook's running commentary.
 *
 * Everything here is presentation: particles, a gentle shake, an animation
 * clock, and the short notes that answer every verb ("Dry at 2 cm -- water it
 * now"). It lives in pg_state's non-persisted tail so that the standalone game
 * and an embedding host get identical feedback from the same pg_update and
 * pg_render, and so none of it can ever reach the plant: the simulation never
 * reads a byte of it, the save codec never writes one, and a render fixture
 * with fx zeroed draws exactly what it drew before fx existed.
 *
 * Determinism: the particle generator is a private xorshift seeded at init,
 * not the persisted RNG stream, because a splash of water is not part of the
 * plant's history and must never shift which leaf a later draw picks.
 */
#ifndef PG_FX_H
#define PG_FX_H

#include "pleb_plant_grower.h"

#include <stdbool.h>
#include <stdint.h>

#define PG_FX_PARTICLE_MAX 96
#define PG_FX_NOTE_MAX 4
#define PG_FX_NOTE_BYTES 160
#define PG_FX_TITLE_BYTES 40

typedef enum pg_particle_kind {
    PG_PARTICLE_DROP = 0,     /* falls, splashes out at the soil line */
    PG_PARTICLE_MIST = 1,     /* drifts and fades, never falls */
    PG_PARTICLE_SPARK = 2,    /* a twinkle: feed, a new leaf, a clean leaf */
    PG_PARTICLE_LEAF = 3,     /* a trimmed scrap, tumbling down */
    PG_PARTICLE_SOIL = 4,     /* a crumb of potting mix */
    PG_PARTICLE_MOTE = 5      /* a dust mote in a sunbeam: ambient */
} pg_particle_kind;

typedef struct pg_particle {
    float x, y, vx, vy;
    float life, max_life;
    float size;
    uint32_t color;
    uint8_t kind;
} pg_particle;

/* How a note should read: a plain observation, good news, a caution. */
typedef enum pg_note_tone {
    PG_TONE_INFO = 0,
    PG_TONE_GOOD = 1,
    PG_TONE_WARN = 2,
    PG_TONE_BAD = 3
} pg_note_tone;

typedef struct pg_note {
    char title[PG_FX_TITLE_BYTES];
    char text[PG_FX_NOTE_BYTES];
    float age;
    uint8_t tone;
    uint8_t tool;             /* pg_tool_icon, or 0xff for none */
} pg_note;

typedef struct pg_fx {
    double time;              /* seconds of pg_update since init */
    float shake;              /* logical pixels, decays */
    float flash;              /* 0..1 white-green bloom, decays */
    float action_t;           /* seconds since the last verb */
    uint8_t action_tool;      /* the tool that verb used, for the pour pose */
    uint32_t seed;            /* xorshift state for particles only */
    uint16_t particle_count;
    pg_particle particles[PG_FX_PARTICLE_MAX];
    uint8_t note_count;       /* newest first */
    pg_note notes[PG_FX_NOTE_MAX];
    bool reduce_motion;       /* no shake, no sway, fewer particles */
    /* What the last frame saw, so a change between frames can be celebrated
     * (a new leaf, a growth stage) or flagged (it just went thirsty). */
    bool primed;
    uint8_t seen_leaves;
    uint8_t seen_stage;
    uint8_t seen_health;
    uint8_t seen_spathe;
    uint8_t seen_vines;

    /* Running tallies for the Records screen. The host reads them and
     * folds the difference into the profile; nothing here is saved. */
    uint32_t tally_actions;
    uint32_t tally_waterings;
    uint32_t tally_feeds;
    uint32_t tally_leaves;
} pg_fx;

/* Reset everything, seeding the particle generator. */
void pg_fx_init(pg_fx *fx, uint32_t seed);

/* Advance particles, decay shake and flash, age notes. */
void pg_fx_step(pg_fx *fx, float seconds);

/* Spawn a burst. (x, y) is a logical point in the plant's own frame (the
 * stage before the scene's nudge). Bursts beyond capacity are dropped. */
void pg_fx_burst(pg_fx *fx, pg_particle_kind kind, float x, float y,
                 int count);

/* Push a note to the top of the notebook. */
void pg_fx_note(pg_fx *fx, uint8_t tone, uint8_t tool, const char *title,
                const char *text);

void pg_fx_shake(pg_fx *fx, float amount);

/* The current shake offset, in logical pixels. Zero under reduce_motion. */
float pg_fx_shake_x(const pg_fx *fx);
float pg_fx_shake_y(const pg_fx *fx);

/* The plant's sway at height fraction `h` (0 = soil, 1 = crown), in logical
 * pixels. A slow two-frequency breeze; zero under reduce_motion. */
float pg_fx_sway(const pg_fx *fx, float h);

#endif /* PG_FX_H */
