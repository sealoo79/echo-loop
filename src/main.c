#define _POSIX_C_SOURCE 200809L
#include "app.h"
#include "clock.h"
#include "map.h"
#include "session.h"
#include "store.h"
#include "term.h"

#include <curses.h>
#include <locale.h>
#include <stdio.h>
#include <unistd.h>

int main(void)
{
    setlocale(LC_ALL, "");
    for (int i = 0; i < LEVELS; i++)
        if (!read_map(&app.maps[i], i + 1))
            return 1;

    app.storage_ok = store_init();
    int saved = load_save(&app.save);
    app.exists = saved == 1;
    app.screen = saved < 0 ? BAD : HOME;

    if (!isatty(0) || !isatty(1)) {
        fprintf(stderr, "Run Echo Loop in a terminal.\n");
        return 1;
    }

    term_init();
    int small = 0;
    session_timing();

    while (!app.closed && !term_interrupted()) {
        app_paint();

        /* 80x24보다 작으면 멈추고, 다시 커지면 기준 시각을 새로 맞춘다 */
        int frozen = LINES < 24 || COLS < 80;
        if (small && !frozen)
            session_timing();
        small = frozen;

        int live = !frozen && (app.screen == PLAY || app.screen == REPLAY);
        int wait = live ? (int)(app.due - clock_now_ms()) : TICK_MS;
        if (wait < 0)
            wait = 0;
        if (wait > TICK_MS)
            wait = TICK_MS;
        timeout(wait);

        int c = getch();
        if (c == KEY_RESIZE || frozen)
            continue;
        if (c != ERR)
            app_input(c);

        while ((app.screen == PLAY || app.screen == REPLAY) && clock_now_ms() >= app.due) {
            app.due += TICK_MS;
            session_tick();
        }
    }

    term_end();
    return 0;
}
