#define _POSIX_C_SOURCE 200809L
#include "app.h"
#include "clock.h"
#include "input.h"
#include "map.h"
#include "session.h"
#include "store.h"
#include "term.h"

#include <curses.h>
#include <locale.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

int main(int argc, char **argv)
{
    if (argc > 2 || (argc == 2 && strcmp(argv[1], "--no-fork") != 0)) {
        fprintf(stderr, "Usage: %s [--no-fork]\n", argv[0]);
        return 1;
    }
    session_set_no_fork(argc == 2);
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
        term_take_resize();
        app_paint();

        /* 80x24보다 작으면 멈추고, 다시 커지면 기준 시각을 새로 맞춘다 */
        int frozen = !term_size_ok();
        if (small && !frozen)
            session_timing();
        small = frozen;

        /* 다음 틱 시각까지만 입력을 기다린다 */
        int live = !frozen && (app.screen == PLAY || app.screen == REPLAY);
        int wait = live ? (int)(app.due - clock_now_ms()) : TICK_MS;
        if (wait > TICK_MS)
            wait = TICK_MS;
        input_wait(wait);

        /* 들어온 키를 모두 처리. 이동 키는 마지막 것이 이번 틱의 행동이 된다. */
        int c;
        while (!app.closed && (c = getch()) != ERR) {
            if (c == KEY_RESIZE || frozen)
                continue;
            app_input(c);
        }
        if (frozen)
            continue;

        while ((app.screen == PLAY || app.screen == REPLAY) && clock_now_ms() >= app.due) {
            app.due += TICK_MS;
            session_tick();
        }
    }

    session_stop_echoes();
    term_end();
    return 0;
}
