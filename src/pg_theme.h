/*
 * pg_theme — one look for every screen.
 *
 * A warm "potting shed" palette and the handful of drawing primitives every
 * screen shares: panels with a soft shadow and a two-tone rim, text at two
 * sizes, buttons, thin bars and icons cut from the authored sheets.
 *
 * Text comes in two sizes on purpose. The stage is 480x270 logical pixels and
 * the 8x16 face at logical scale fits only 60 columns, which is why the old
 * HUD had room for four words. SMALL draws the same face at half the view
 * scale -- 4x8 logical, still whole screen pixels at every integer scale --
 * which doubles what a panel can say without a single blurred glyph.
 *
 * Nothing here allocates, reads a clock or mutates game state, so every
 * caller keeps pg_render's guarantees.
 */
#ifndef PG_THEME_H
#define PG_THEME_H

#include "pleb_plant_grower.h"

#include "kilix_top_down_soft.h"
#include "kilix_top_down_view.h"

#include <stdbool.h>
#include <stdint.h>

/* The palette. Cream ink on walnut, a sage-leaf accent and honey gold. */
#define PG_INK          UINT32_C(0xf3ead6)
#define PG_INK_MUTED    UINT32_C(0xb8a689)
#define PG_INK_DIM      UINT32_C(0x7d6d58)
#define PG_INK_SHADOW   UINT32_C(0x120d09)
#define PG_PANEL        UINT32_C(0x241a12)
#define PG_PANEL_HI     UINT32_C(0x3b2b1e)
#define PG_PANEL_RIM    UINT32_C(0x9b7a52)
#define PG_PANEL_RIM_LO UINT32_C(0x5a4330)
#define PG_ACCENT       UINT32_C(0x9cc46a)
#define PG_ACCENT_DEEP  UINT32_C(0x5f8a3a)
#define PG_GOLD         UINT32_C(0xe8b64a)
#define PG_WATER        UINT32_C(0x7cc0e6)
#define PG_WARN         UINT32_C(0xe39a52)
#define PG_DANGER       UINT32_C(0xd65a4a)

typedef enum pg_text_size {
    PG_TEXT_SMALL = 0,   /* half the view scale: 4x8 logical */
    PG_TEXT_BODY = 1,    /* the view scale: 8x16 logical */
    PG_TEXT_TITLE = 2    /* twice the view scale: 16x32 logical */
} pg_text_size;

typedef enum pg_align {
    PG_ALIGN_LEFT = 0,
    PG_ALIGN_CENTER = 1,
    PG_ALIGN_RIGHT = 2
} pg_align;

/* Logical width of one character, and of a string, at a size. */
float pg_text_advance(const ki_td_view *view, pg_text_size size);
float pg_text_line_height(const ki_td_view *view, pg_text_size size);
float pg_text_width(const ki_td_view *view, pg_text_size size,
                    const char *text);

/* Draw a line of text with a one-screen-pixel drop shadow. (x, y) is the top
 * edge in logical pixels; alignment is about x. */
void pg_text(ki_td_soft_renderer *renderer, const ki_td_view *view,
             float x, float y, const char *text, uint32_t color,
             pg_text_size size, pg_align align);

/* Word-wrap `text` into a box `width` logical pixels wide, at most
 * `max_lines` lines. Returns the number of lines drawn. A word longer than a
 * line is broken rather than allowed to run out of the box. */
int pg_text_wrapped(ki_td_soft_renderer *renderer, const ki_td_view *view,
                    float x, float y, float width, const char *text,
                    uint32_t color, pg_text_size size, int max_lines);

/* Count the lines pg_text_wrapped would draw, without drawing. */
int pg_text_wrap_count(const ki_td_view *view, float width, const char *text,
                       pg_text_size size);

/* A panel: soft shadow, walnut body, light rim on top, dark rim below. */
void pg_panel(ki_td_soft_renderer *renderer, const ki_td_view *view,
              float x, float y, float w, float h, float alpha);

/* A flat inset well, for bars and list rows. */
void pg_well(ki_td_soft_renderer *renderer, const ki_td_view *view,
             float x, float y, float w, float h, uint32_t color, float alpha);

/* A button face. `state` 0 = idle, 1 = hovered/focused, 2 = pressed. */
void pg_button(ki_td_soft_renderer *renderer, const ki_td_view *view,
               float x, float y, float w, float h, int state);

/* A thin horizontal bar, filled from the left. */
void pg_bar(ki_td_soft_renderer *renderer, const ki_td_view *view,
            float x, float y, float w, float h, float fraction,
            uint32_t color);

/* Fill the whole stage with a colour at alpha (fades, dims, the dusk wash). */
void pg_wash(ki_td_soft_renderer *renderer, const ki_td_view *view,
             uint32_t color, float alpha);

/* An icon from one of the two interface sheets (pg_state.h), drawn into a
 * `size`-square logical box at (x, y). When the sheet did not load, the few
 * icons the menus depend on (stars, the lock, pause, fast-forward, sun,
 * moon, drop, leaf) are drawn from primitives instead, so no screen ever
 * shows a hole where an emblem should be. */
void pg_icon(ki_td_soft_renderer *renderer, const ki_td_view *view,
             const pg_graphics *graphics, uint8_t sheet, uint8_t cell,
             float x, float y, float size, float alpha);

/* One cell of a species atlas or the pot sheet, scaled into a w x h box,
 * bottom-centred. Returns false when the art is absent. */
bool pg_species_sprite(ki_td_soft_renderer *renderer, const ki_td_view *view,
                       const pg_graphics *graphics, uint8_t species,
                       uint8_t stage, uint8_t health, float x, float y,
                       float w, float h);
bool pg_pot_sprite(ki_td_soft_renderer *renderer, const ki_td_view *view,
                   const pg_graphics *graphics, uint8_t pot, float x, float y,
                   float w, float h);

/* Linear interpolate two 0xRRGGBB colours. */
uint32_t pg_mix(uint32_t a, uint32_t b, float t);

/* Pick the line colour for a 0..5 health index. */
uint32_t pg_health_color(uint8_t health);

#endif /* PG_THEME_H */
