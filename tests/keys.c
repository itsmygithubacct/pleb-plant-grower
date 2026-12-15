/* Exercise the standalone translator without linking it into the plant core. */
#include "pg_term.h"

#include <stdio.h>
#include <stdlib.h>

#define CHECK(condition) do { \
    if (!(condition)) { \
        fprintf(stderr, "input check failed on line %d: %s\n", __LINE__, #condition); \
        return EXIT_FAILURE; \
    } \
} while (0)

int main(void)
{
    pg_input input = {0};
    kittyin_event event = {0};
    kittykb_event *key = &event.data.key;
    event.kind = KITTYIN_EVENT_KEY;
    key->action = KITTYKB_ACTION_PRESS;
    key->key = 3u;
    pg_term_translate(&event, &input, NULL, 0, 0);
    CHECK(!input.any_key && !input.quit);
    key->key = 'c';
    key->modifiers = KITTYKB_MOD_CTRL;
    pg_term_translate(&event, &input, NULL, 0, 0);
    CHECK(!input.any_key && !input.quit && !input.check_soil);
    key->key = 0x0441u;
    key->base_layout_key = 'c';
    pg_term_translate(&event, &input, NULL, 0, 0);
    CHECK(!input.any_key && !input.quit && !input.check_soil);

    key->key = 'c';
    key->base_layout_key = KITTYKB_KEY_NONE;
    key->modifiers = 0u;
    pg_term_translate(&event, &input, NULL, 0, 0);
    CHECK(input.check_soil && !input.quit);
    pg_term_input_reset(&input);
    key->key = KITTYKB_KEY_ESCAPE;
    pg_term_translate(&event, &input, NULL, 0, 0);
    CHECK(input.cancel && !input.quit);
    pg_term_input_reset(&input);
    key->action = KITTYKB_ACTION_REPEAT;
    pg_term_translate(&event, &input, NULL, 0, 0);
    CHECK(!input.cancel && !input.quit);
    key->action = KITTYKB_ACTION_PRESS;
    key->key = 'q';
    pg_term_translate(&event, &input, NULL, 0, 0);
    CHECK(input.quit);
    puts("test-keys: PASS");
    return EXIT_SUCCESS;
}
