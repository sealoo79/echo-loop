#include "app.h"
#include "keys.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

int main(void)
{
    const enum Screen destinations[] = {HOME, BAD, NOTICE};
    for (unsigned i = 0; i < sizeof destinations / sizeof destinations[0]; i++) {
        app = (App){.screen = destinations[i], .after = BAD, .storage_ok = 1};
        snprintf(app.notice, sizeof app.notice, "SAVE DISABLED");
        app_begin_splash(1000);
        assert(app.screen == SPLASH && app.splash_elapsed == 0);
        const int keys[] = {'\n', ' ', 27, '1', '2', 'o', 'p', 'y', 'w', 'k'};
        for (unsigned k = 0; k < sizeof keys / sizeof keys[0]; k++) {
            app_input(keys[k]);
            app_key_down(keys[k]);
            app_key_up(keys[k]);
            assert(app.screen == SPLASH && !app.closed && app.pending == '.');
        }
        assert(keys_action() == '.');
        app_advance(900);
        assert(app.splash_elapsed == 0);
        app_advance(2600);
        assert(app.screen == SPLASH && app.splash_elapsed == 1600);
        app_advance(1000 + APP_SPLASH_MS);
        assert(app.screen == SPLASH && app.splash_elapsed == APP_SPLASH_MS);
        app_advance(1000 + APP_SPLASH_MS + APP_SPLASH_READY_MS - 1);
        assert(app.screen == SPLASH);
        app_advance(1000 + APP_SPLASH_MS + APP_SPLASH_READY_MS);
        assert(app.screen == destinations[i] && app.g.tick == 0);
        assert(app.after == BAD && strcmp(app.notice, "SAVE DISABLED") == 0);
    }
    app = (App){.screen = HOME};
    app_begin_splash(0);
    app_advance(100000);
    assert(app.screen == HOME && app.g.tick == 0);
    puts("PASS: splash ignores keys, reaches READY, restores menu or storage notice");
    return 0;
}
