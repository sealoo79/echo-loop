#define _DARWIN_C_SOURCE
#define _DEFAULT_SOURCE
#include "term.h"
#include "input.h"

#include <curses.h>
#include <signal.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <unistd.h>

static volatile sig_atomic_t interrupted;
static volatile sig_atomic_t resized;
static int active;

/* 시그널 핸들러에서는 플래그만 세운다. 화면 정리는 메인 루프가 한다. */
static void on_quit(int sig)
{
    (void)sig;
    interrupted = 1;
}

static void on_resize(int sig)
{
    (void)sig;
    resized = 1;
}

static void set_handler(int sig, void (*handler)(int))
{
    struct sigaction sa;
    memset(&sa, 0, sizeof sa);
    sa.sa_handler = handler;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = 0; /* poll()이 EINTR로 바로 깨어나도록 SA_RESTART는 쓰지 않음 */
    sigaction(sig, &sa, NULL);
}

static int window_size(int *rows, int *cols)
{
    struct winsize ws;
    if (ioctl(STDOUT_FILENO, TIOCGWINSZ, &ws) < 0 || ws.ws_row == 0 || ws.ws_col == 0)
        return 0;
    *rows = ws.ws_row;
    *cols = ws.ws_col;
    return 1;
}

void term_init(void)
{
    initscr();
    active = 1;
    atexit(term_end);
    cbreak();
    noecho();
    keypad(stdscr, TRUE);
    nodelay(stdscr, TRUE);
    curs_set(0);
    set_escdelay(25);
    input_setup_events();

    /* initscr()가 등록한 curses의 SIGWINCH 처리를 우리 핸들러로 바꾼다 */
    set_handler(SIGINT, on_quit);
    set_handler(SIGTERM, on_quit);
    set_handler(SIGWINCH, on_resize);
    set_handler(SIGPIPE, SIG_IGN);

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

int term_take_resize(void)
{
    if (!resized)
        return 0;
    resized = 0;
    int rows, cols;
    if (window_size(&rows, &cols))
        resizeterm(rows, cols);
    return 1;
}

int term_size_ok(void)
{
    int rows, cols;
    if (!window_size(&rows, &cols))
        return LINES >= TERM_MIN_H && COLS >= TERM_MIN_W;
    return rows >= TERM_MIN_H && cols >= TERM_MIN_W;
}

void term_end(void)
{
    if (!active)
        return;
    active = 0;
    input_restore_keyboard();
    endwin();
}
