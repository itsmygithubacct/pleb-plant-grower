/*
 * test_plant_clip — no backdrop ever cuts off the plant.
 *
 * Each backdrop plate draws its counter or shelf at its own height, and the
 * plant composite is nudged up or down to stand on it. A high shelf
 * therefore lifts the plant, and before 0.2.0 the bright corner's shelf
 * lifted the tallest sprites past the top of the frame: a mature or
 * specimen plant lost the top of its canopy.
 *
 * This walks every backdrop (the six scenes, Plain and the greenhouse
 * bench) x every species x every growth stage x every health row, by day
 * and by night (the calathea folds up at night), and every spathe state of
 * the peace lily. It asks the renderer where each sprite's opaque pixels
 * land (pg_render_plant_extent, which shares its placement code with the
 * draw calls) and requires all of them inside the 480x270 stage.
 *
 * It runs against the real art, so it needs every plant atlas and every
 * scene plate to load. A missing plate would hide exactly the case under
 * test, so that is a failure too, not a skip.
 */
#include "pg_plant.h"
#include "pg_render.h"
#include "pg_sim.h"
#include "pg_state.h"

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define CHECK(condition) do { \
    if (!(condition)) { \
        (void)fprintf(stderr, "%s:%d: CHECK failed: %s\n", \
                      __FILE__, __LINE__, #condition); \
        return false; \
    } \
} while (0)

static const char *const SCENES[] = {
    "sunny-sill", "bright-corner", "study-desk", "plain-studio",
    "kitchen-shelf", "steamy-bath"
};
#define SCENE_COUNT (sizeof SCENES / sizeof SCENES[0])
/* Plus Plain (no plate) and the greenhouse bench. */
#define BACKDROP_COUNT (SCENE_COUNT + 2u)

static pg_graphics GRAPHICS;
static pg_state STATE;

static const char *backdrop_name(size_t backdrop)
{
    if (backdrop < SCENE_COUNT) return SCENES[backdrop];
    return backdrop == SCENE_COUNT ? "plain" : "greenhouse";
}

static bool set_backdrop(size_t backdrop)
{
    GRAPHICS.greenhouse_active = false;
    if (backdrop < SCENE_COUNT) {
        CHECK(pg_graphics_set_scene(&GRAPHICS, SCENES[backdrop]));
        CHECK(GRAPHICS.scenes[GRAPHICS.scene].plate_loaded);
    } else {
        (void)pg_graphics_set_scene(&GRAPHICS, NULL);
        if (backdrop == SCENE_COUNT + 1u) {
            CHECK(GRAPHICS.greenhouse_valid);
            GRAPHICS.greenhouse_active = true;
        }
    }
    return true;
}

/* Put plant 0 in the given health row, and check it took. */
static bool set_health(pg_plant *plant, uint8_t health)
{
    const pg_species *species = pg_content_species(plant->species_id);
    size_t index;

    plant->life_state = (uint8_t)PG_LIFE_ACTIVE;
    plant->turgor = 9500u;
    plant->root_health = 9000u;
    plant->light_debt = 0u;
    plant->salt = 0u;
    plant->nutrition = 8000u;
    plant->crisp_dose = 0u;
    plant->scorch_dose = 0u;
    plant->pest_mites = 0u;
    for (index = 0u; index < (size_t)PG_DLI_RING; ++index) {
        plant->dli_ring[index] = species != NULL ? species->dli_thriving_c
                                                 : 0u;
    }
    switch (health) {
    case PG_HEALTH_THRIVING: break;
    case PG_HEALTH_HEALTHY: plant->nutrition = 3000u; break;
    case PG_HEALTH_THIRSTY: plant->turgor = 3000u; break;
    case PG_HEALTH_DISTRESSED: plant->root_health = 3000u; break;
    case PG_HEALTH_CRITICAL: plant->root_health = 1000u; break;
    default: plant->life_state = (uint8_t)PG_LIFE_DEAD; break;
    }
    CHECK(pg_plant_health(plant) == health);
    return true;
}

static bool go_to(bool night)
{
    int tries;
    STATE.anchor.last_wall_s = INT64_C(1813244400);   /* a June noon */
    for (tries = 0; tries < 48; ++tries) {
        if (pg_sim_env_now(&STATE, 0u).is_daylight != night) return true;
        STATE.anchor.last_wall_s += 1800;
    }
    CHECK(false);
}

static bool test_clip(void)
{
    char error[256];
    size_t backdrop;
    unsigned checked = 0u;
    int worst[BACKDROP_COUNT];
    bool ok = true;

    CHECK(pg_graphics_init(&GRAPHICS, "assets", error, sizeof error));
    pg_init(&STATE, 99u);
    STATE.plant_count = 1u;

    for (backdrop = 0u; backdrop < BACKDROP_COUNT; ++backdrop) {
        unsigned species;
        CHECK(set_backdrop(backdrop));
        worst[backdrop] = PG_LOGICAL_HEIGHT;
        for (species = 0u; species < (unsigned)PG_SPECIES_COUNT; ++species) {
            unsigned stage;
            CHECK(GRAPHICS.plant_atlas_valid[species]);
            for (stage = 0u; stage < (unsigned)PG_STAGE_COUNT; ++stage) {
                unsigned health;
                for (health = 0u; health < (unsigned)PG_HEALTH_COUNT;
                     ++health) {
                    unsigned spathe;
                    unsigned spathes = species == PG_SPECIES_PEACE_LILY
                                     ? 4u : 1u;
                    for (spathe = 0u; spathe < spathes; ++spathe) {
                        int night;
                        for (night = 0; night < 2; ++night) {
                            pg_plant *plant = &STATE.plants[0];
                            pg_rect r;
                            plant->species_id = (uint8_t)species;
                            plant->growth_stage = (uint8_t)stage;
                            plant->spathe_state = (uint8_t)spathe;
                            CHECK(set_health(plant, (uint8_t)health));
                            CHECK(go_to(night != 0));
                            CHECK(pg_render_plant_extent(&STATE, &GRAPHICS,
                                                         0u, &r));
                            checked += 1u;
                            if (r.y0 < worst[backdrop]) {
                                worst[backdrop] = r.y0;
                            }
                            if (r.y0 < 0 || r.x0 < 0 ||
                                r.x1 > PG_LOGICAL_WIDTH ||
                                r.y1 > PG_LOGICAL_HEIGHT) {
                                (void)fprintf(stderr,
                                    "clipped: %s species %u stage %u "
                                    "health %u spathe %u %s: "
                                    "(%d,%d)-(%d,%d)\n",
                                    backdrop_name(backdrop), species, stage,
                                    health, spathe, night ? "night" : "day",
                                    r.x0, r.y0, r.x1, r.y1);
                                ok = false;
                            }
                        }
                    }
                }
            }
        }
    }
    for (backdrop = 0u; backdrop < BACKDROP_COUNT; ++backdrop) {
        (void)printf("  %-14s highest plant pixel at y=%d\n",
                     backdrop_name(backdrop), worst[backdrop]);
    }
    (void)printf("  %u placements checked\n", checked);
    pg_graphics_shutdown(&GRAPHICS);
    return ok;
}

int main(void)
{
    if (!test_clip()) {
        (void)fprintf(stderr, "plant-clip: FAILED\n");
        return 1;
    }
    (void)printf("plant-clip: PASS\n");
    return 0;
}
