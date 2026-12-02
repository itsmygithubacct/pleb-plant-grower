/*
 * pg_fx — see pg_fx.h.
 */
#include "pg_fx.h"

#include "pg_scene.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

static uint32_t fx_next(pg_fx *fx)
{
    uint32_t x = fx->seed != 0u ? fx->seed : UINT32_C(0x9e3779b9);
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    fx->seed = x;
    return x;
}

/* Uniform in [lo, hi). */
static float fx_range(pg_fx *fx, float lo, float hi)
{
    float unit = (float)(fx_next(fx) >> 8) / 16777216.0f;
    return lo + (hi - lo) * unit;
}

void pg_fx_init(pg_fx *fx, uint32_t seed)
{
    if (fx == NULL) return;
    memset(fx, 0, sizeof *fx);
    fx->seed = seed != 0u ? seed : UINT32_C(0x2545f491);
    fx->action_t = 99.0f;
    fx->action_tool = 0xffu;
}

void pg_fx_step(pg_fx *fx, float seconds)
{
    uint16_t index = 0u;

    if (fx == NULL || !(seconds > 0.0f)) return;
    if (seconds > 0.25f) seconds = 0.25f;
    fx->time += (double)seconds;
    fx->action_t += seconds;
    fx->shake *= expf(-seconds * 7.0f);
    if (fx->shake < 0.05f) fx->shake = 0.0f;
    fx->flash -= seconds * 1.6f;
    if (fx->flash < 0.0f) fx->flash = 0.0f;

    while (index < fx->particle_count) {
        pg_particle *p = &fx->particles[index];
        p->life += seconds;
        if (p->life >= p->max_life) {
            fx->particles[index] = fx->particles[fx->particle_count - 1u];
            fx->particle_count = (uint16_t)(fx->particle_count - 1u);
            continue;
        }
        switch ((pg_particle_kind)p->kind) {
        case PG_PARTICLE_DROP:
        case PG_PARTICLE_SOIL:
            p->vy += 260.0f * seconds;
            break;
        case PG_PARTICLE_LEAF:
            p->vy += 60.0f * seconds;
            if (p->vy > 30.0f) p->vy = 30.0f;
            p->vx = 14.0f * sinf((float)fx->time * 5.0f + p->size * 3.0f);
            break;
        case PG_PARTICLE_MIST:
            p->vx *= expf(-seconds * 2.5f);
            p->vy = p->vy * expf(-seconds * 2.5f) - 2.0f * seconds;
            p->size += seconds * 3.0f;
            break;
        case PG_PARTICLE_SPARK:
            p->vy -= 8.0f * seconds;
            break;
        case PG_PARTICLE_MOTE:
            p->vx = 2.0f * sinf((float)fx->time * 0.7f + p->size * 9.0f);
            break;
        default:
            break;
        }
        p->x += p->vx * seconds;
        p->y += p->vy * seconds;
        /* Drops and crumbs stop at the soil line rather than falling through
         * the pot: the pot is in front, so they simply end there. */
        if ((p->kind == PG_PARTICLE_DROP || p->kind == PG_PARTICLE_SOIL) &&
            p->y > (float)PG_POT_RIM_Y + 4.0f && p->vy > 0.0f &&
            p->x > (float)PG_POT_CX - 70.0f && p->x < (float)PG_POT_CX + 70.0f &&
            p->max_life - p->life > 0.12f) {
            p->max_life = p->life + 0.12f;
            p->vy = -20.0f;
            p->vx *= 0.3f;
        }
        index += 1u;
    }

    for (index = 0u; index < fx->note_count; ++index) {
        fx->notes[index].age += seconds;
    }
}

void pg_fx_burst(pg_fx *fx, pg_particle_kind kind, float x, float y,
                 int count)
{
    int made;

    if (fx == NULL || count <= 0) return;
    if (fx->reduce_motion) count = (count + 2) / 3;
    for (made = 0; made < count; ++made) {
        pg_particle *p;
        if (fx->particle_count >= (uint16_t)PG_FX_PARTICLE_MAX) return;
        p = &fx->particles[fx->particle_count++];
        memset(p, 0, sizeof *p);
        p->kind = (uint8_t)kind;
        p->x = x;
        p->y = y;
        switch (kind) {
        case PG_PARTICLE_DROP:
            p->x += fx_range(fx, -26.0f, 26.0f);
            p->y += fx_range(fx, -30.0f, 0.0f);
            p->vx = fx_range(fx, -6.0f, 6.0f);
            p->vy = fx_range(fx, 20.0f, 70.0f);
            p->max_life = fx_range(fx, 0.6f, 1.1f);
            p->size = fx_range(fx, 1.0f, 2.0f);
            p->color = (fx_next(fx) & 1u) ? 0x9fd6f2u : 0x6fb6e0u;
            break;
        case PG_PARTICLE_MIST:
            p->x += fx_range(fx, -6.0f, 6.0f);
            p->y += fx_range(fx, -6.0f, 6.0f);
            p->vx = fx_range(fx, -30.0f, 30.0f);
            p->vy = fx_range(fx, -22.0f, 8.0f);
            p->max_life = fx_range(fx, 0.9f, 1.8f);
            p->size = fx_range(fx, 1.5f, 3.0f);
            p->color = 0xe4f2f6u;
            break;
        case PG_PARTICLE_SPARK:
            p->x += fx_range(fx, -30.0f, 30.0f);
            p->y += fx_range(fx, -30.0f, 10.0f);
            p->vx = fx_range(fx, -6.0f, 6.0f);
            p->vy = fx_range(fx, -14.0f, -2.0f);
            p->max_life = fx_range(fx, 0.6f, 1.4f);
            p->size = fx_range(fx, 0.0f, 1.0f);
            p->color = (fx_next(fx) % 3u == 0u) ? 0xfff2b0u : 0xd8f09au;
            break;
        case PG_PARTICLE_LEAF:
            p->x += fx_range(fx, -24.0f, 24.0f);
            p->y += fx_range(fx, -40.0f, -6.0f);
            p->vy = fx_range(fx, -6.0f, 6.0f);
            p->max_life = fx_range(fx, 1.2f, 2.0f);
            p->size = fx_range(fx, 0.0f, 1.0f);
            p->color = (fx_next(fx) & 1u) ? 0x8a7a3au : 0x6f8a3eu;
            break;
        case PG_PARTICLE_SOIL:
            p->x += fx_range(fx, -20.0f, 20.0f);
            p->vx = fx_range(fx, -40.0f, 40.0f);
            p->vy = fx_range(fx, -80.0f, -30.0f);
            p->max_life = fx_range(fx, 0.5f, 0.9f);
            p->size = fx_range(fx, 1.0f, 2.0f);
            p->color = (fx_next(fx) & 1u) ? 0x4a3524u : 0x5e4330u;
            break;
        case PG_PARTICLE_MOTE:
        default:
            p->x += fx_range(fx, -90.0f, 90.0f);
            p->y += fx_range(fx, -80.0f, 20.0f);
            p->vy = fx_range(fx, -3.0f, 3.0f);
            p->max_life = fx_range(fx, 3.0f, 6.0f);
            p->size = fx_range(fx, 0.0f, 1.0f);
            p->color = 0xfff0c8u;
            break;
        }
    }
}

void pg_fx_note(pg_fx *fx, uint8_t tone, uint8_t tool, const char *title,
                const char *text)
{
    pg_note *note;

    if (fx == NULL) return;
    /* The same note twice in a row is refreshed, not stacked: pressing check
     * three times should not fill the notebook with three copies. */
    if (fx->note_count > 0u &&
        strcmp(fx->notes[0].text, text != NULL ? text : "") == 0 &&
        strcmp(fx->notes[0].title, title != NULL ? title : "") == 0) {
        fx->notes[0].age = 0.0f;
        return;
    }
    memmove(&fx->notes[1], &fx->notes[0],
            sizeof fx->notes[0] * (size_t)(PG_FX_NOTE_MAX - 1));
    if (fx->note_count < (uint8_t)PG_FX_NOTE_MAX) fx->note_count += 1u;
    note = &fx->notes[0];
    memset(note, 0, sizeof *note);
    (void)snprintf(note->title, sizeof note->title, "%s",
                   title != NULL ? title : "");
    (void)snprintf(note->text, sizeof note->text, "%s",
                   text != NULL ? text : "");
    note->tone = tone;
    note->tool = tool;
}

void pg_fx_shake(pg_fx *fx, float amount)
{
    if (fx == NULL) return;
    if (amount > fx->shake) fx->shake = amount;
}

float pg_fx_shake_x(const pg_fx *fx)
{
    if (fx == NULL || fx->reduce_motion || fx->shake <= 0.0f) return 0.0f;
    return fx->shake * sinf((float)fx->time * 61.0f);
}

float pg_fx_shake_y(const pg_fx *fx)
{
    if (fx == NULL || fx->reduce_motion || fx->shake <= 0.0f) return 0.0f;
    return fx->shake * 0.6f * cosf((float)fx->time * 47.0f);
}

float pg_fx_sway(const pg_fx *fx, float h)
{
    float t;

    if (fx == NULL || fx->reduce_motion || fx->time <= 0.0) return 0.0f;
    if (h < 0.0f) h = 0.0f;
    if (h > 1.0f) h = 1.0f;
    t = (float)fx->time;
    return h * h * (0.9f * sinf(t * 1.3f) + 0.35f * sinf(t * 3.1f + 1.0f));
}
