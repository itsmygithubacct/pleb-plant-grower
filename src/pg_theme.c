/*
 * pg_theme — see pg_theme.h.
 */
#include "pg_theme.h"

#include "pg_plant.h"
#include "pg_state.h"

#include "kilix_top_down_soft.h"
#include "kilix_top_down_view.h"

#include <math.h>
#include <string.h>

/* The 8x16 face is ASCII. Authored strings are UTF-8 and use a few
 * typographic characters -- an em dash in the care reasons, curly quotes --
 * that would otherwise draw as a row of question marks. Fold the common ones
 * to their ASCII spelling and anything else to a single '?'. */
static void ascii_fold(const char *in, char *out, size_t capacity)
{
    size_t o = 0u;
    const unsigned char *p = (const unsigned char *)in;

    if (capacity == 0u) return;
    while (*p != 0u && o + 1u < capacity) {
        if (*p < 0x80u) {
            out[o++] = (char)*p++;
            continue;
        }
        if (p[0] == 0xe2u && p[1] == 0x80u && p[2] != 0u) {
            const char *rep = "?";
            switch (p[2]) {
            case 0x93u: case 0x94u: rep = "-"; break;
            case 0x98u: case 0x99u: rep = "'"; break;
            case 0x9cu: case 0x9du: rep = "\""; break;
            case 0xa6u: rep = "..."; break;
            default: break;
            }
            while (*rep != '\0' && o + 1u < capacity) out[o++] = *rep++;
            p += 3;
            continue;
        }
        if (p[0] == 0xc2u && p[1] == 0xb0u) {        /* degree sign */
            p += 2;
            continue;
        }
        /* Any other multi-byte sequence: one '?' for the whole codepoint. */
        out[o++] = '?';
        ++p;
        while ((*p & 0xc0u) == 0x80u) ++p;
    }
    out[o] = '\0';
}

/* The integer text scale, in screen pixels per font pixel, for a size. */
static int text_scale(const ki_td_view *view, pg_text_size size)
{
    int base = (int)floorf(view->scale + 0.5f);
    int scale;

    if (base < 1) base = 1;
    switch (size) {
    case PG_TEXT_SMALL: scale = base / 2; break;
    case PG_TEXT_TITLE: scale = base * 2; break;
    default:            scale = base;     break;
    }
    if (scale < 1) scale = 1;
    if (scale > 8) scale = 8;
    return scale;
}

float pg_text_advance(const ki_td_view *view, pg_text_size size)
{
    if (view == NULL || !(view->scale > 0.0f)) return 8.0f;
    return (float)(sr_font_advance(SR_FONT_FIXED_8X16) *
                   text_scale(view, size)) / view->scale;
}

float pg_text_line_height(const ki_td_view *view, pg_text_size size)
{
    if (view == NULL || !(view->scale > 0.0f)) return 16.0f;
    return (float)(sr_font_height(SR_FONT_FIXED_8X16) *
                   text_scale(view, size)) / view->scale;
}

float pg_text_width(const ki_td_view *view, pg_text_size size,
                    const char *text)
{
    if (text == NULL) return 0.0f;
    return (float)strlen(text) * pg_text_advance(view, size);
}

void pg_text(ki_td_soft_renderer *renderer, const ki_td_view *view,
             float x, float y, const char *text, uint32_t color,
             pg_text_size size, pg_align align)
{
    sr_canvas *canvas;
    int scale;
    float sx;
    float sy;
    float width;

    char folded[256];

    if (renderer == NULL || view == NULL || text == NULL || text[0] == '\0') {
        return;
    }
    canvas = ki_td_soft_canvas(renderer);
    if (canvas == NULL) return;
    ascii_fold(text, folded, sizeof folded);
    text = folded;
    scale = text_scale(view, size);
    width = pg_text_width(view, size, text);
    if (align == PG_ALIGN_CENTER) x -= width * 0.5f;
    else if (align == PG_ALIGN_RIGHT) x -= width;
    sx = (float)ki_td_screen_x(view, x);
    sy = (float)ki_td_screen_y(view, y);
    /* One screen pixel of shadow per text pixel: crisp at every size, and
     * enough to hold cream ink over a sunlit plate. */
    sr_text_in(SR_FONT_FIXED_8X16, canvas, sx + (float)scale,
               sy + (float)scale, text, PG_INK_SHADOW, 0.85f, scale);
    sr_text_in(SR_FONT_FIXED_8X16, canvas, sx, sy, text, color, 1.0f, scale);
}

/* The wrap walk, shared by the drawing and the counting entry points. */
static int wrap_walk(ki_td_soft_renderer *renderer, const ki_td_view *view,
                     float x, float y, float width, const char *text,
                     uint32_t color, pg_text_size size, int max_lines)
{
    char line[128];
    size_t columns;
    float advance = pg_text_advance(view, size);
    float height = pg_text_line_height(view, size);
    char folded[512];
    const char *cursor = folded;
    int lines = 0;

    if (text == NULL || advance <= 0.0f) return 0;
    ascii_fold(text, folded, sizeof folded);
    columns = (size_t)(width / advance);
    if (columns < 4u) columns = 4u;
    if (columns >= sizeof line) columns = sizeof line - 1u;

    while (*cursor != '\0' && (max_lines <= 0 || lines < max_lines)) {
        size_t take = 0u;
        size_t last_space = 0u;
        size_t index;
        bool hard_break = false;

        while (*cursor == ' ') ++cursor;
        if (*cursor == '\0') break;
        for (index = 0u; cursor[index] != '\0' && index < columns; ++index) {
            if (cursor[index] == '\n') { hard_break = true; break; }
            if (cursor[index] == ' ') last_space = index;
        }
        if (hard_break) {
            take = index;
        } else if (cursor[index] == '\0') {
            take = index;
        } else if (cursor[index] == ' ') {
            take = index;
        } else if (last_space > 0u) {
            take = last_space;
        } else {
            take = columns;
        }
        memcpy(line, cursor, take);
        line[take] = '\0';
        /* The last permitted line ends in an ellipsis when text remains. */
        if (max_lines > 0 && lines == max_lines - 1 && cursor[take] != '\0' &&
            !(cursor[take] == ' ' && cursor[take + 1u] == '\0')) {
            if (take + 3u > columns) take = columns >= 3u ? columns - 3u : 0u;
            line[take] = '\0';
            (void)strcat(line, "...");
        }
        if (renderer != NULL) {
            pg_text(renderer, view, x, y + (float)lines * height, line, color,
                    size, PG_ALIGN_LEFT);
        }
        lines += 1;
        cursor += take;
        if (*cursor == '\n') ++cursor;
    }
    return lines;
}

int pg_text_wrapped(ki_td_soft_renderer *renderer, const ki_td_view *view,
                    float x, float y, float width, const char *text,
                    uint32_t color, pg_text_size size, int max_lines)
{
    if (renderer == NULL || view == NULL) return 0;
    return wrap_walk(renderer, view, x, y, width, text, color, size,
                     max_lines);
}

int pg_text_wrap_count(const ki_td_view *view, float width, const char *text,
                       pg_text_size size)
{
    if (view == NULL) return 0;
    return wrap_walk(NULL, view, 0.0f, 0.0f, width, text, 0u, size, 0);
}

/* Screen-pixel rectangle helpers: rims are one or two SCREEN pixels, never a
 * logical pixel, which at 4x would be a four-pixel slab. */
static void px_rect(ki_td_soft_renderer *renderer, int x0, int y0, int x1,
                    int y1, uint32_t color, float alpha)
{
    if (x1 <= x0 || y1 <= y0) return;
    ki_td_soft_fill_rect_px(renderer, (float)x0, (float)y0, (float)(x1 - x0),
                            (float)(y1 - y0), color, alpha);
}

static int rim_px(const ki_td_view *view)
{
    int rim = (int)floorf(view->scale * 0.5f + 0.5f);
    return rim < 1 ? 1 : rim;
}

void pg_panel(ki_td_soft_renderer *renderer, const ki_td_view *view,
              float x, float y, float w, float h, float alpha)
{
    int x0, y0, x1, y1, rim, corner;

    if (renderer == NULL || view == NULL || w <= 0.0f || h <= 0.0f) return;
    x0 = ki_td_screen_x(view, x);
    y0 = ki_td_screen_y(view, y);
    x1 = ki_td_screen_x(view, x + w);
    y1 = ki_td_screen_y(view, y + h);
    rim = rim_px(view);
    corner = rim * 2;

    /* Shadow: two soft steps down and to the right. */
    px_rect(renderer, x0 + corner, y1, x1 + rim, y1 + rim * 2, PG_INK_SHADOW,
            0.30f * alpha);
    px_rect(renderer, x1, y0 + corner, x1 + rim * 2, y1 + rim, PG_INK_SHADOW,
            0.30f * alpha);

    /* Body with notched corners, so it reads as a rounded card. */
    px_rect(renderer, x0 + corner, y0, x1 - corner, y1, PG_PANEL, 0.90f * alpha);
    px_rect(renderer, x0, y0 + corner, x0 + corner, y1 - corner, PG_PANEL,
            0.90f * alpha);
    px_rect(renderer, x1 - corner, y0 + corner, x1, y1 - corner, PG_PANEL,
            0.90f * alpha);
    px_rect(renderer, x0 + rim, y0 + rim, x0 + corner, y0 + corner, PG_PANEL,
            0.90f * alpha);
    px_rect(renderer, x1 - corner, y0 + rim, x1 - rim, y0 + corner, PG_PANEL,
            0.90f * alpha);
    px_rect(renderer, x0 + rim, y1 - corner, x0 + corner, y1 - rim, PG_PANEL,
            0.90f * alpha);
    px_rect(renderer, x1 - corner, y1 - corner, x1 - rim, y1 - rim, PG_PANEL,
            0.90f * alpha);

    /* Rims: warm light on top and left, dark below and right. */
    px_rect(renderer, x0 + corner, y0, x1 - corner, y0 + rim, PG_PANEL_RIM,
            alpha);
    px_rect(renderer, x0, y0 + corner, x0 + rim, y1 - corner, PG_PANEL_RIM,
            0.85f * alpha);
    px_rect(renderer, x0 + corner, y1 - rim, x1 - corner, y1, PG_PANEL_RIM_LO,
            alpha);
    px_rect(renderer, x1 - rim, y0 + corner, x1, y1 - corner, PG_PANEL_RIM_LO,
            alpha);
    /* Corner pixels of the rim. */
    px_rect(renderer, x0 + rim, y0 + rim, x0 + corner, y0 + corner,
            PG_PANEL_RIM, 0.85f * alpha);
    px_rect(renderer, x1 - corner, y0 + rim, x1 - rim, y0 + corner,
            PG_PANEL_RIM, 0.6f * alpha);
    px_rect(renderer, x0 + rim, y1 - corner, x0 + corner, y1 - rim,
            PG_PANEL_RIM_LO, 0.8f * alpha);
    px_rect(renderer, x1 - corner, y1 - corner, x1 - rim, y1 - rim,
            PG_PANEL_RIM_LO, alpha);
    /* A faint inner highlight line under the top rim. */
    px_rect(renderer, x0 + corner, y0 + rim, x1 - corner, y0 + rim * 2,
            PG_PANEL_HI, 0.8f * alpha);
}

void pg_well(ki_td_soft_renderer *renderer, const ki_td_view *view,
             float x, float y, float w, float h, uint32_t color, float alpha)
{
    int x0, y0, x1, y1, rim;

    if (renderer == NULL || view == NULL || w <= 0.0f || h <= 0.0f) return;
    x0 = ki_td_screen_x(view, x);
    y0 = ki_td_screen_y(view, y);
    x1 = ki_td_screen_x(view, x + w);
    y1 = ki_td_screen_y(view, y + h);
    rim = rim_px(view) > 1 ? rim_px(view) / 2 : 1;
    px_rect(renderer, x0, y0, x1, y1, color, alpha);
    px_rect(renderer, x0, y0, x1, y0 + rim, PG_INK_SHADOW, 0.45f * alpha);
    px_rect(renderer, x0, y1 - rim, x1, y1, PG_PANEL_HI, 0.6f * alpha);
}

void pg_button(ki_td_soft_renderer *renderer, const ki_td_view *view,
               float x, float y, float w, float h, int state)
{
    int x0, y0, x1, y1, rim;
    uint32_t face;
    uint32_t top;
    uint32_t bottom;

    if (renderer == NULL || view == NULL || w <= 0.0f || h <= 0.0f) return;
    x0 = ki_td_screen_x(view, x);
    y0 = ki_td_screen_y(view, y);
    x1 = ki_td_screen_x(view, x + w);
    y1 = ki_td_screen_y(view, y + h);
    rim = rim_px(view);
    face = state == 0 ? PG_PANEL_HI : pg_mix(PG_PANEL_HI, PG_ACCENT_DEEP, 0.55f);
    top = state == 2 ? PG_PANEL_RIM_LO : (state == 1 ? PG_ACCENT : PG_PANEL_RIM);
    bottom = state == 2 ? PG_PANEL_RIM : PG_PANEL_RIM_LO;

    px_rect(renderer, x0 + rim, y1, x1 + rim, y1 + rim, PG_INK_SHADOW, 0.35f);
    px_rect(renderer, x0 + rim, y0, x1 - rim, y1, face, 0.95f);
    px_rect(renderer, x0, y0 + rim, x0 + rim, y1 - rim, face, 0.95f);
    px_rect(renderer, x1 - rim, y0 + rim, x1, y1 - rim, face, 0.95f);
    px_rect(renderer, x0 + rim, y0, x1 - rim, y0 + rim, top, 1.0f);
    px_rect(renderer, x0 + rim, y1 - rim, x1 - rim, y1, bottom, 1.0f);
    px_rect(renderer, x0, y0 + rim, x0 + rim, y1 - rim, top, 0.7f);
    px_rect(renderer, x1 - rim, y0 + rim, x1, y1 - rim, bottom, 0.9f);
}

void pg_bar(ki_td_soft_renderer *renderer, const ki_td_view *view,
            float x, float y, float w, float h, float fraction,
            uint32_t color)
{
    int x0, y0, x1, y1, fill;

    if (renderer == NULL || view == NULL || w <= 0.0f || h <= 0.0f) return;
    if (!(fraction >= 0.0f)) fraction = 0.0f;
    if (fraction > 1.0f) fraction = 1.0f;
    x0 = ki_td_screen_x(view, x);
    y0 = ki_td_screen_y(view, y);
    x1 = ki_td_screen_x(view, x + w);
    y1 = ki_td_screen_y(view, y + h);
    if (y1 <= y0) y1 = y0 + 1;
    px_rect(renderer, x0, y0, x1, y1, PG_INK_SHADOW, 0.65f);
    fill = x0 + (int)((float)(x1 - x0) * fraction + 0.5f);
    px_rect(renderer, x0, y0, fill, y1, color, 1.0f);
    /* A one-pixel highlight on the fill's top edge. */
    px_rect(renderer, x0, y0, fill, y0 + 1, pg_mix(color, 0xffffffu, 0.35f),
            0.8f);
}

void pg_wash(ki_td_soft_renderer *renderer, const ki_td_view *view,
             uint32_t color, float alpha)
{
    if (renderer == NULL || view == NULL || !(alpha > 0.0f)) return;
    ki_td_soft_fill_rect(renderer, view, 0.0f, 0.0f, (float)PG_LOGICAL_WIDTH,
                         (float)PG_LOGICAL_HEIGHT, color, alpha);
}

uint32_t pg_mix(uint32_t a, uint32_t b, float t)
{
    uint32_t out = 0u;
    int shift;

    if (!(t > 0.0f)) return a & 0xffffffu;
    if (t >= 1.0f) return b & 0xffffffu;
    for (shift = 0; shift <= 16; shift += 8) {
        float ca = (float)((a >> shift) & 0xffu);
        float cb = (float)((b >> shift) & 0xffu);
        uint32_t c = (uint32_t)(ca + (cb - ca) * t + 0.5f);
        out |= (c & 0xffu) << shift;
    }
    return out;
}

uint32_t pg_health_color(uint8_t health)
{
    switch (health) {
    case PG_HEALTH_THRIVING:   return PG_ACCENT;
    case PG_HEALTH_HEALTHY:    return UINT32_C(0x86b45e);
    case PG_HEALTH_THIRSTY:    return PG_GOLD;
    case PG_HEALTH_DISTRESSED: return PG_WARN;
    case PG_HEALTH_CRITICAL:   return PG_DANGER;
    default:                   return PG_INK_DIM;
    }
}

/* ---- icons and sprites ---------------------------------------------------- */

static bool sheet_cell(const pg_graphics *graphics, uint8_t sheet,
                       uint8_t cell, ki_td_rgba8 *out)
{
    kilix_asset_region region;

    if (graphics == NULL || sheet >= (uint8_t)PG_SHEET_COUNT ||
        !graphics->sheet_valid[sheet] || cell >= 16u) {
        return false;
    }
    region = kilix_asset_atlas_cell(&graphics->sheet_grid[sheet],
                                    (unsigned)(cell % 4u),
                                    (unsigned)(cell / 4u));
    if (!kilix_asset_region_is_valid(&region)) return false;
    *out = ki_td_rgba8_make(region.pixels, (int)region.width,
                            (int)region.height);
    out->stride = region.stride;
    return true;
}

static void star_shape(ki_td_soft_renderer *renderer, const ki_td_view *view,
                       float cx, float cy, float r, uint32_t color,
                       float alpha)
{
    int point;
    for (point = 0; point < 5; ++point) {
        float a0 = -1.5708f + (float)point * 1.2566f;
        float a1 = a0 + 0.6283f;
        float a2 = a0 - 0.6283f;
        ki_td_soft_line(renderer, view, cx, cy, cx + cosf(a0) * r,
                        cy + sinf(a0) * r, r * 0.42f, color, alpha);
        ki_td_soft_line(renderer, view, cx + cosf(a1) * r * 0.45f,
                        cy + sinf(a1) * r * 0.45f, cx + cosf(a2) * r * 0.45f,
                        cy + sinf(a2) * r * 0.45f, r * 0.3f, color, alpha);
    }
    ki_td_soft_fill_circle(renderer, view, cx, cy, r * 0.42f, color, alpha);
}

static void icon_fallback(ki_td_soft_renderer *renderer,
                          const ki_td_view *view, uint8_t sheet, uint8_t cell,
                          float x, float y, float size, float alpha)
{
    float cx = x + size * 0.5f;
    float cy = y + size * 0.5f;
    float r = size * 0.38f;

    if (sheet == (uint8_t)PG_SHEET_ICONS) {
        switch ((pg_icon_id)cell) {
        case PG_ICON_STAR:
            star_shape(renderer, view, cx, cy + 0.5f, r + 0.6f, PG_INK_SHADOW,
                       alpha * 0.8f);
            star_shape(renderer, view, cx, cy, r, PG_GOLD, alpha);
            return;
        case PG_ICON_STAR_EMPTY:
            star_shape(renderer, view, cx, cy, r, PG_PANEL_RIM_LO, alpha);
            return;
        case PG_ICON_LOCK:
            ki_td_soft_fill_rect(renderer, view, cx - r * 0.7f, cy - r * 0.1f,
                                 r * 1.4f, r * 1.1f, PG_GOLD, alpha);
            ki_td_soft_line(renderer, view, cx - r * 0.4f, cy - r * 0.1f,
                            cx - r * 0.4f, cy - r * 0.7f, 1.0f, PG_INK_MUTED,
                            alpha);
            ki_td_soft_line(renderer, view, cx + r * 0.4f, cy - r * 0.1f,
                            cx + r * 0.4f, cy - r * 0.7f, 1.0f, PG_INK_MUTED,
                            alpha);
            ki_td_soft_line(renderer, view, cx - r * 0.4f, cy - r * 0.7f,
                            cx + r * 0.4f, cy - r * 0.7f, 1.0f, PG_INK_MUTED,
                            alpha);
            return;
        case PG_ICON_SUN:
            ki_td_soft_fill_circle(renderer, view, cx, cy, r * 0.6f, PG_GOLD,
                                   alpha);
            return;
        case PG_ICON_MOON:
            ki_td_soft_fill_circle(renderer, view, cx, cy, r * 0.6f,
                                   UINT32_C(0xe8e2c8), alpha);
            ki_td_soft_fill_circle(renderer, view, cx + r * 0.3f,
                                   cy - r * 0.2f, r * 0.5f, PG_PANEL, alpha);
            return;
        case PG_ICON_DROP:
            ki_td_soft_fill_circle(renderer, view, cx, cy + r * 0.2f,
                                   r * 0.5f, PG_WATER, alpha);
            ki_td_soft_line(renderer, view, cx, cy - r * 0.6f, cx,
                            cy + r * 0.1f, r * 0.5f, PG_WATER, alpha);
            return;
        case PG_ICON_PAUSE:
            ki_td_soft_fill_rect(renderer, view, cx - r * 0.6f, cy - r * 0.7f,
                                 r * 0.45f, r * 1.4f, PG_INK, alpha);
            ki_td_soft_fill_rect(renderer, view, cx + r * 0.15f,
                                 cy - r * 0.7f, r * 0.45f, r * 1.4f, PG_INK,
                                 alpha);
            return;
        case PG_ICON_FAST:
            ki_td_soft_line(renderer, view, cx - r * 0.7f, cy - r * 0.6f, cx,
                            cy, 1.2f, PG_INK, alpha);
            ki_td_soft_line(renderer, view, cx - r * 0.7f, cy + r * 0.6f, cx,
                            cy, 1.2f, PG_INK, alpha);
            ki_td_soft_line(renderer, view, cx, cy - r * 0.6f, cx + r * 0.7f,
                            cy, 1.2f, PG_INK, alpha);
            ki_td_soft_line(renderer, view, cx, cy + r * 0.6f, cx + r * 0.7f,
                            cy, 1.2f, PG_INK, alpha);
            return;
        case PG_ICON_LEAF:
        case PG_ICON_SEEDLING:
            ki_td_soft_fill_ellipse(renderer, view, cx, cy, r * 0.45f, r * 0.8f,
                                    PG_ACCENT, alpha);
            return;
        default:
            break;
        }
    }
    /* Everything else: a small neutral disc, never a hole. */
    ki_td_soft_fill_circle(renderer, view, cx, cy, r * 0.5f, PG_INK_MUTED,
                           alpha * 0.8f);
}

void pg_icon(ki_td_soft_renderer *renderer, const ki_td_view *view,
             const pg_graphics *graphics, uint8_t sheet, uint8_t cell,
             float x, float y, float size, float alpha)
{
    ki_td_rgba8 sprite;
    int box;

    if (renderer == NULL || view == NULL || !(size > 0.0f)) return;
    if (!sheet_cell(graphics, sheet, cell, &sprite)) {
        icon_fallback(renderer, view, sheet, cell, x, y, size, alpha);
        return;
    }
    box = (int)(size + 0.5f);
    if (box < 1) box = 1;
    ki_td_soft_rgba_tinted(renderer, view, x, y, &sprite, box, box,
                           UINT32_C(0xffffff), alpha);
}

bool pg_species_sprite(ki_td_soft_renderer *renderer, const ki_td_view *view,
                       const pg_graphics *graphics, uint8_t species,
                       uint8_t stage, uint8_t health, float x, float y,
                       float w, float h)
{
    kilix_asset_region region;
    ki_td_rgba8 sprite;
    float side;

    if (graphics == NULL || species >= (uint8_t)PG_SPECIES_COUNT ||
        !graphics->plant_atlas_valid[species]) {
        return false;
    }
    region = kilix_asset_atlas_cell(&graphics->plant_grid[species],
                                    stage < 4u ? stage : 3u,
                                    health < 6u ? health : 5u);
    if (!kilix_asset_region_is_valid(&region)) return false;
    sprite = ki_td_rgba8_make(region.pixels, (int)region.width,
                              (int)region.height);
    sprite.stride = region.stride;
    side = w < h ? w : h;
    ki_td_soft_rgba_tinted(renderer, view, x + (w - side) * 0.5f,
                           y + (h - side), &sprite, (int)side, (int)side,
                           UINT32_C(0xffffff), 1.0f);
    return true;
}

bool pg_pot_sprite(ki_td_soft_renderer *renderer, const ki_td_view *view,
                   const pg_graphics *graphics, uint8_t pot, float x, float y,
                   float w, float h)
{
    kilix_asset_region region;
    ki_td_rgba8 sprite;
    float scale;
    float dw;
    float dh;

    if (graphics == NULL || !graphics->overlay_valid[PG_OVERLAY_POTS]) {
        return false;
    }
    region = kilix_asset_atlas_cell(&graphics->overlay_grid[PG_OVERLAY_POTS],
                                    pot < 4u ? pot : 0u, 0u);
    if (!kilix_asset_region_is_valid(&region)) return false;
    sprite = ki_td_rgba8_make(region.pixels, (int)region.width,
                              (int)region.height);
    sprite.stride = region.stride;
    scale = w / (float)region.width;
    if (h / (float)region.height < scale) scale = h / (float)region.height;
    dw = (float)region.width * scale;
    dh = (float)region.height * scale;
    ki_td_soft_rgba_tinted(renderer, view, x + (w - dw) * 0.5f, y + (h - dh),
                           &sprite, (int)dw, (int)dh, UINT32_C(0xffffff),
                           1.0f);
    return true;
}
