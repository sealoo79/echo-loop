#define _POSIX_C_SOURCE 200809L
#include "term.h"
#include "input.h"

#include <curses.h>
#include <signal.h>

static volatile sig_atomic_t interrupted;

static void caught(int sig)
{
    (void)sig;
    interrupted = 1;
}

void term_init(void)
{
    initscr();
    cbreak();
    noecho();
    keypad(stdscr, TRUE);
    curs_set(0);
    set_escdelay(25);
    input_setup_events();
    signal(SIGINT, caught);
    signal(SIGTERM, caught);

    if (has_colors()) {
        start_color();
        use_default_colors();
        /* 256색이면 남색 배경 */
        int bg = COLORS >= 256 ? 17 : -1;
        short fg[] = {0, COLOR_CYAN, COLOR_WHITE, COLOR_MAGENTA, COLOR_BLUE,
                      COLOR_RED, COLOR_GREEN, COLOR_YELLOW, COLOR_BLUE};
        for (int i = 1; i <= 8; i++)
            init_pair(i, fg[i], bg);
        bkgd(COLOR_PAIR(2));
    }
}

int term_interrupted(void)
{
    return interrupted;
}

void term_end(void)
{
    input_restore_keyboard();
    endwin();
}
