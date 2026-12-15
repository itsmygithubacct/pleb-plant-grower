/*
 * pg_shell — the game around the plant: title, menus, modes, pause, records.
 *
 * Up to 0.1, the binary opened straight onto the plant, and Ctrl-C was the
 * only way out. The shell is the frame a game needs around its play. It has:
 *
 *   - a title screen, with the player's own plant sitting in one of the pots;
 *   - the two modes: Home (the real-clock plant) and Greenhouse (timed
 *     commissions, see pg_greenhouse.h);
 *   - pause, settings, records, help and a quit that saves;
 *   - an attract demo that plays itself when the title is left alone.
 *
 * It sits beside the core, not inside it. kilix-land embeds the core and
 * calls pg_update/pg_render on its own plant. It never sees the shell, so
 * nothing here may be required for the plant to work.
 *
 * The shell owns no storage. The host passes it the home plant, a second
 * pg_state for commissions and the demo, the settings and the profile, and
 * saves them when the shell says something changed.
 */
#ifndef PG_SHELL_H
#define PG_SHELL_H

#include "pleb_plant_grower.h"

#include "pg_autopilot.h"
#include "pg_greenhouse.h"
#include "pg_profile.h"
#include "pg_state.h"

#include "kilix_ui.h"

#include <stdbool.h>
#include <stdint.h>

typedef enum pg_shell_screen {
    PG_SHELL_TITLE = 0,
    PG_SHELL_HOME,          /* playing the home plant                     */
    PG_SHELL_COMMISSIONS,   /* the Greenhouse list                        */
    PG_SHELL_GREENHOUSE,    /* playing a commission                       */
    PG_SHELL_RESULTS,
    PG_SHELL_PAUSE,
    PG_SHELL_SETTINGS,
    PG_SHELL_RECORDS,
    PG_SHELL_HELP,
    PG_SHELL_DEMO,
    PG_SHELL_SCREEN_COUNT
} pg_shell_screen;

/* Seconds the title waits, untouched, before the demo starts. */
#define PG_SHELL_ATTRACT_SECONDS 25.0f

/* How long the demo plays before it hands back to the title. */
#define PG_SHELL_DEMO_SECONDS 50.0f

typedef struct pg_shell {
    uint8_t screen;
    uint8_t back;              /* where Esc returns from settings/help      */
    uint8_t playing;           /* HOME or GREENHOUSE: what pause covers     */
    float screen_time;         /* seconds on the current screen             */
    float fade;                /* 1 -> 0: the fade-in after a change        */
    float idle;                /* seconds without input, for the demo       */
    bool quit;

    kilix_ui_focus title_menu;
    kilix_ui_focus pause_menu;
    kilix_ui_focus settings_menu;
    kilix_ui_focus commissions;
    int8_t hover;              /* the row under the pointer, or -1          */

    pg_state *home;
    pg_state *greenhouse;      /* commissions and the demo                  */
    pg_settings *settings;
    pg_profile *profile;
    pg_graphics *graphics;

    pg_run run;
    float intro;               /* seconds of the goal banner still to show  */
    bool new_best;
    uint8_t demo_commission;
    float demo_time;
    pg_autopilot pilot;
    float pilot_timer;

    float played_seconds;      /* not yet folded into the profile           */
    bool profile_dirty;
    bool settings_dirty;
    bool home_dirty;           /* the home plant changed: save it           */
} pg_shell;

void pg_shell_init(pg_shell *shell, pg_state *home, pg_state *greenhouse,
                   pg_settings *settings, pg_profile *profile,
                   pg_graphics *graphics);

/* Start on the home plant rather than the title (an embedder's choice, and
 * what PLEB_PLANT_SKIP_TITLE asks for). */
void pg_shell_open_home(pg_shell *shell);

/* End play and account for the current session before the host saves. */
void pg_shell_request_quit(pg_shell *shell);

/* One 60 Hz frame: route the input, advance whatever is being played. */
void pg_shell_step(pg_shell *shell, const pg_input *in, double seconds);

/* Draw the current screen. Fits its own view like pg_render. */
bool pg_shell_render(pg_shell *shell, ki_td_soft_renderer *renderer,
                     pg_render_result *result);

/* The state whose audio events should be played right now. */
pg_state *pg_shell_audio_state(pg_shell *shell);

/* The music scene for the current screen (a pg_music_scene_id). */
uint32_t pg_shell_music(const pg_shell *shell);

/* The backdrop scene the room should show, or NULL for the procedural
 * stage. The host applies it with pg_graphics_set_scene when it changes. */
const char *pg_shell_backdrop(const pg_shell *shell);

#endif /* PG_SHELL_H */
