#define _DARWIN_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#include "app.h"

#include <assert.h>
#include <curses.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* 시작 메뉴, 스테이지 선택, 리플레이 목록은 터미널 전체를 쓴다. */
static char rows[60][201];
static int lines, cols;

static void capture(void)
{
    for (int y = 0; y < lines; y++) {
        for (int x = 0; x < cols; x++) {
            chtype ch = mvinch(y, x) & A_CHARTEXT;
            rows[y][x] = ch >= 32 && ch < 127 ? (char)ch : '?';
        }
        rows[y][cols] = 0;
    }
}

/* 문자열이 있는 행, 없으면 -1. col에는 시작 열 */
static int find(const char *s, int *col)
{
    for (int y = 0; y < lines; y++) {
        char *p = strstr(rows[y], s);
        if (p) {
            if (col)
                *col = (int)(p - rows[y]);
            return y;
        }
    }
    return -1;
}

static int corner(int y, int x)
{
    return (mvinch(y, x) & A_ALTCHARSET) != 0;
}

static void paint(enum Screen screen, int h, int w)
{
    resizeterm(h, w);
    lines = h;
    cols = w;
    app.screen = screen;
    app_paint();
    capture();
}

static void check_home(int h, int w)
{
    paint(HOME, h, w);
    int col, title = find("E C H O   L O O P", &col);
    assert(title >= 0 && col == (w - 17) / 2);
    int first = find("[1]  NEW GAME", &col), last = find("[4]  REPLAY", NULL);
    assert(first > title && last > first && last < h - 1);
    /* 부제와 아래 설명 줄은 없다. */
    assert(find("A time-loop", NULL) < 0 && find("Hold a plate", NULL) < 0);
    assert(find("Use a number", NULL) < 0);
    assert(col > 1 && col + 13 < w - 1);
    assert(corner(0, 0) && corner(0, w - 1) && corner(h - 1, 0) && corner(h - 1, w - 1));
    /* 큰 터미널에서는 메뉴가 80x24 영역보다 넓게 퍼진다. */
    if (h >= 40)
        assert(title < (h - 24) / 2 + 3 && last - first >= 8);
}

/* 새 게임 확인: 제목과 테두리는 두고, 메뉴 자리에 흰 글씨의 질문만 */
static void check_replace(int h, int w)
{
    paint(HOME, h, w);
    int middle = (find("[1]  NEW GAME", NULL) + find("[4]  REPLAY", NULL)) / 2;
    paint(NEWCHECK, h, w);
    const char *ask = "REPLACE SAVED GAME? (Y/N)";
    int col, title = find("E C H O   L O O P", NULL), row = find(ask, &col);
    assert(title >= 0 && row > title && col == (w - (int)strlen(ask)) / 2);
    assert(abs(row - middle) <= 1);
    assert(PAIR_NUMBER(mvinch(row, col) & A_COLOR) == 2);
    assert(corner(0, 0) && corner(0, w - 1) && corner(h - 1, 0) && corner(h - 1, w - 1));
    assert(find("NEW GAME", NULL) < 0 && find("CONTINUE", NULL) < 0 && find("LOAD", NULL) < 0);
}

int main(void)
{
    setenv("TERM", "xterm-256color", 1);
    FILE *out = fopen("/dev/null", "w"), *in = fopen("/dev/null", "r");
    assert(out && in);
    SCREEN *scr = newterm(NULL, out, in);
    assert(scr);
    if (has_colors())
        start_color();

    static const char *names[LEVELS] = {"Threshold", "Relay", "Crossing", "Junction", "Convergence"};
    for (int i = 0; i < LEVELS; i++)
        snprintf(app.maps[i].name, sizeof app.maps[i].name, "%s", names[i]);
    app.storage_ok = 1;
    app.exists = 1;
    app.save = (Save){.stage = 3, .done = 1, .finished = 2, .rewinds = {1, 2}};

    check_home(24, 80);
    check_home(50, 160);

    app.back = HOME;
    paint(LOAD, 50, 160);
    int col, top = find("E C H O   L O O P", &col);
    assert(top >= 0 && col == (160 - 17) / 2);
    assert(find("STAGE SELECT", NULL) < 0 && find("Use a number", NULL) < 0);
    /* 맵 이름과 LEVEL 대신 난이도 별. 별을 쓸 수 없는 환경(C 로캘)에서는 *와 - */
    int r1 = find("[1]  *----", NULL), r5 = find("[5]  *****", NULL);
    assert(r1 > top && r5 - r1 >= 8);
    assert(strstr(rows[r1], "CLEAR") && strstr(rows[find("[3]  ***--", NULL)], "PLAYING"));
    assert(strstr(rows[find("[4]  ****-", NULL)], "LOCKED"));
    assert(find("Threshold", NULL) < 0 && find("LEVEL", NULL) < 0);
    assert(find("ESC BACK", NULL) < 0);

    app.back = REPLAY;
    paint(LOAD, 30, 100);
    /* 리플레이 목록에도 부제와 안내 줄은 없다. */
    assert(find("[1]  *----", NULL) >= 0);
    assert(find("REPLAY ARCHIVE", NULL) < 0 && find("Use a number", NULL) < 0);
    assert(find("ESC BACK", NULL) < 0);
    assert(strstr(rows[find("[3]  ***--", NULL)], "LOCKED"));
    assert(corner(29, 99));

    /* 마지막 스테이지를 깨면 큰 축하 문구와 Enter 안내만 */
    paint(ENDING, 24, 80);
    const char *done = "C O N G R A T U L A T I O N S";
    assert(find(done, &col) == 10 && col == (80 - (int)strlen(done)) / 2);
    assert(mvinch(10, col) & A_BOLD);
    assert(find("Press to [ENTER]", NULL) == 13);
    assert(find("E C H O", NULL) < 0 && find("ALL STAGES", NULL) < 0);
    assert(find("REWINDS", NULL) < 0 && find("EXIT", NULL) < 0);

    /* 다 깬 뒤의 스테이지 선택에서 마지막 줄은 PLAYING이 아니라 CLEAR */
    Save keep = app.save;
    app.save = (Save){.stage = LEVELS, .finished = LEVELS};
    app.back = HOME;
    paint(LOAD, 24, 80);
    assert(strstr(rows[find("[5]  *****", NULL)], "CLEAR"));
    assert(find("PLAYING", NULL) < 0);
    app.save = keep;

    /* 시작 메뉴에서 연 종료 확인은 흰 글씨의 질문 하나만 */
    app.prev = HOME;
    paint(QUIT, 40, 120);
    const char *quit = "Q U I T ?   ( Y / N )";
    int qy = find(quit, &col);
    assert(qy == 40 / 2 && col == (120 - (int)strlen(quit)) / 2);
    assert((mvinch(qy, col) & A_BOLD) && PAIR_NUMBER(mvinch(qy, col) & A_COLOR) == 2);
    for (int y = 0; y < 40; y++)
        if (y != qy)
            assert(strspn(rows[y], " ") == 120);
    assert(!corner(0, 0) && !corner(39, 119));
    /* 다른 화면에서 연 종료 확인은 전과 같다. */
    app.prev = ENDING;
    paint(QUIT, 40, 120);
    assert(find("QUIT? (Y/N)", NULL) >= 0 && !corner(0, 0));

    check_replace(24, 80);
    check_replace(40, 120);

    /* 메뉴가 아닌 화면은 지금처럼 가운데 80x24 영역만 쓴다. */
    paint(BAD, 40, 120);
    const char *ask = "SAVE FILE CORRUPTED - START NEW GAME? (Y/N)";
    assert(find(ask, &col) == (40 - 24) / 2 + 10 && col == (120 - (int)strlen(ask)) / 2);
    assert(!corner(0, 0));

    /* 게임 화면 아래 안내는 80칸 영역 가운데 */
    static const char *hint = "ENTER START   /   ESC STAGES";
    app.g = (Game){.m = &app.maps[0]};
    app.maps[0].w = app.maps[0].h = 3;
    paint(READY, 40, 120);
    assert(find(hint, &col) == (40 - 24) / 2 + 23 && col == (120 - (int)strlen(hint)) / 2);

    endwin();
    delscreen(scr);
    fclose(out);
    fclose(in);
    puts("PASS: full-screen home, stage select and replay archive");
    return 0;
}
