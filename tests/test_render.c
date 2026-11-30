#define _DARWIN_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#include "game.h"
#include "app.h"
#include "map.h"
#include "render.h"
#include "sim.h"

#include <assert.h>
#include <curses.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

/* 실제 스테이지 맵과 상관없이 쓰는 테스트용 맵 (발판 2개 → 문 A) */
static const char *fixture =
    "Fixture 150 3 2\n"
    "1 A\n"
    "1 A\n"
    "############\n"
    "#@..a..A..!#\n"
    "#...b..#...#\n"
    "############\n";

static void use_fixture_map(void)
{
    char dir[] = "/tmp/echo-loop-render-XXXXXX";
    assert(mkdtemp(dir) && chdir(dir) == 0 && mkdir("maps", 0700) == 0);
    FILE *f = fopen("maps/9.map", "w");
    assert(f);
    fputs(fixture, f);
    fclose(f);
}

/*
 * 실제 터미널 없이 curses 화면 버퍼에 그린 뒤 다시 읽어서 확인한다.
 * 출력은 /dev/null 로 보내므로 화면에는 아무것도 나오지 않는다.
 */
static char rows[24][81];

static void capture(void)
{
    for (int y = 0; y < 24; y++) {
        for (int x = 0; x < 80; x++) {
            chtype ch = mvinch(y, x) & A_CHARTEXT;
            rows[y][x] = ch >= 32 && ch < 127 ? (char)ch : '?';
        }
        rows[y][80] = 0;
    }
}

static int screen_has(const char *s)
{
    for (int y = 0; y < 24; y++)
        if (strstr(rows[y], s))
            return 1;
    return 0;
}

/* 문자열이 있는 줄과 시작 열. 없으면 -1 */
static int find(const char *s, int *col)
{
    for (int y = 0; y < 24; y++) {
        char *p = strstr(rows[y], s);
        if (p) {
            *col = (int)(p - rows[y]);
            return y;
        }
    }
    return -1;
}

static int pair_at(Pos p, const Map *m)
{
    int y0 = 3 + (18 - m->h) / 2, x0 = 20 + (60 - m->w) / 2;
    return PAIR_NUMBER(mvinch(y0 + p.y, x0 + p.x) & A_COLOR);
}

int main(void)
{
    setenv("TERM", "xterm-256color", 1);
    FILE *out = fopen("/dev/null", "w");
    FILE *in = fopen("/dev/null", "r");
    assert(out && in);
    SCREEN *scr = newterm(NULL, out, in);
    assert(scr);
    resizeterm(24, 80);
    if (has_colors())
        start_color();

    /* 최대 3회차 맵의 3회차: Echo 2개 + 지금의 플레이어 */
    use_fixture_map();
    Map m;
    assert(read_map(&m, 9));
    Game g = {.m = &m};
    reset_loop(&g, 2);
    g.actor[0] = m.plate[0];                          /* 1회차 Echo는 발판 a 위 */
    g.actor[1] = (Pos){m.start.x + 1, m.start.y};     /* 2회차 Echo */
    g.actor[2] = (Pos){m.start.x, m.start.y + 1};     /* 지금의 플레이어 */
    step(&g, '.', "..");

    erase();
    draw_field(&g, "LIVE", 1);
    capture();

    /* 상단: 왼쪽 스테이지 번호, 가운데 남은 시간(초:1/100초), 오른쪽 회차와 되돌리기 */
    int col;
    assert(find("STAGE 9", &col) == 0 && col == 0);
    assert(!screen_has("ECHO LOOP") && !screen_has("Fixture") && !screen_has("TIME"));
    assert(find("14:90", &col) == 0 && col == (80 - 5) / 2);
    /* 되돌리기와 회차는 첫 줄 오른쪽에 함께 */
    assert(find("REWIND 1     LOOP 3/3", &col) == 0 && col == 80 - 21);
    assert(screen_has(" a  ON   > A"));     /* Echo가 밟은 발판 */
    assert(screen_has(" b  OFF  > A"));
    assert(screen_has(" A  CLOSED"));       /* 발판 b가 비어 있어 문은 닫힘 */
    assert(screen_has("PLAYER"));
    assert(screen_has("[WASD] MOVE   [ENTER] START   [P] REWIND   [O] END LOOP   [ESC] STAGES"));

    /* 상자가 없는 맵에서는 상자 안내를 보이지 않는다. */
    assert(!screen_has("BOX"));

    /* 바닥의 상자는 기호로, 범례와 조작 안내에도 나온다. */
    Map boxed = m;
    boxed.nb = 1;
    boxed.box[0] = (Pos){2, 2};
    Game bg = g;
    bg.m = &boxed;
    bg.box[0] = boxed.box[0];
    bg.held[0] = 0;
    erase();
    draw_field(&bg, "LIVE", 1);
    capture();
    int by = 3 + (18 - m.h) / 2 + 2, bx = 20 + (60 - m.w) / 2 + 2;
    assert(rows[by][bx] != '.' && rows[by][bx] != ' ');
    assert(screen_has("BOX") && screen_has("[K] BOX"));
    bg.held[0] = 3;
    erase();
    draw_field(&bg, "LIVE", 1);
    capture();
    assert(rows[by][bx] == '.');    /* 든 상자는 바닥에 그리지 않는다. */

    /* 마지막 회차에는 다음 회차 표시가 없다. */
    assert(!screen_has("NEXT"));

    /* 다음 회차의 시작 칸에는 회차 번호를 뒤집어 보여 준다. 그 뒤 회차는 보여 주지 않는다. */
    Map apart = m;
    apart.round_start[1] = (Pos){2, 2};
    apart.round_start[2] = (Pos){3, 2};
    Game ng = {.m = &apart};
    reset_loop(&ng, 0);
    erase();
    draw_field(&ng, "LIVE", 1);
    capture();
    assert(rows[by][bx] == '2' && (mvinch(by, bx) & A_REVERSE));
    assert(rows[by][bx + 1] == '.' && screen_has("2 NEXT START"));
    /* 누가 그 칸에 서 있으면 그 기호를 뒤집어서 보여 준다. */
    ng.actor[0] = apart.round_start[1];
    erase();
    draw_field(&ng, "LIVE", 1);
    capture();
    assert(rows[by][bx] != '2' && (mvinch(by, bx) & A_REVERSE));
    /* 따로 정하지 않은 다음 회차는 @에서 시작한다. */
    apart.round_start[1] = (Pos){0, 0};
    ng.actor[0] = (Pos){2, 2};
    erase();
    draw_field(&ng, "LIVE", 1);
    capture();
    assert(rows[by - 1][bx - 1] == '2');
    /* 회차를 시작하고 5초(50틱) 동안만 보여 준다. */
    ng.tick = 49;
    erase();
    draw_field(&ng, "LIVE", 1);
    capture();
    assert(rows[by - 1][bx - 1] == '2' && screen_has("NEXT START"));
    ng.tick = 50;
    erase();
    draw_field(&ng, "LIVE", 1);
    capture();
    assert(rows[by - 1][bx - 1] == '.' && !screen_has("NEXT"));
    assert(!(mvinch(by - 1, bx - 1) & A_REVERSE));
    ng.tick = 0;
    /* 리플레이에서는 보여 주지 않는다. */
    app.screen = REPLAY;
    erase();
    draw_field(&ng, "REPLAY", 1);
    capture();
    assert(!screen_has("NEXT") && rows[by - 1][bx - 1] == '.');
    /* 리플레이에는 하단의 키 설명이 없다. 범례는 남는다. */
    assert(!screen_has("[WASD]") && !screen_has("[ESC]") && !screen_has("REPLAY"));
    assert(screen_has("PLAYER"));
    app.screen = HOME;
    erase();
    draw_field(&g, "LIVE", 1);
    capture();

    /* Echo 1·2와 플레이어 색이 모두 다름 */
    int c0 = pair_at(g.actor[0], &m), c1 = pair_at(g.actor[1], &m), cp = pair_at(g.actor[2], &m);
    assert(c0 != c1 && c0 != cp && c1 != cp);

    /* 발판 두 개를 모두 밟으면 문이 열림 */
    g.actor[1] = m.plate[1];
    step(&g, '.', "..");
    erase();
    draw_field(&g, "LIVE", 1);
    capture();
    assert(screen_has(" A  OPEN"));

    /* 되돌리기 화면: 시간 자리에 PAUSE, 맵을 가리는 큰 창 가운데에 전체 회차 */
    Game rg = {.m = &m};
    reset_loop(&rg, 1);
    app.g = rg;
    app.screen = REWIND;
    app.back = PLAY;
    app.storage_ok = 1;
    app_paint();
    capture();
    int rc;
    assert(find("PAUSE", &rc) == 0 && rc == (80 - 5) / 2);
    assert(!screen_has("SELECT LOOP") && !screen_has("14:"));
    /* 이 화면의 Esc는 취소 */
    assert(screen_has("[ESC] CANCEL") && !screen_has("[ESC] STAGES"));
    int ry = find("[LOOP 1]   [LOOP 2]   [LOOP 3]", &rc);
    assert(ry == 11 && rc == (80 - 30) / 2);
    /* 돌아갈 수 있는 회차(지금 회차까지)는 흰색, 그 뒤는 회색 */
    assert(!(mvinch(ry, rc + 1) & A_DIM) && !(mvinch(ry, rc + 12) & A_DIM));
    assert(mvinch(ry, rc + 23) & A_DIM);
    /* 창은 가운데에 두고, 그 안의 맵은 흐리게 비친다. */
    assert((mvinch(7, 12) & A_ALTCHARSET) && (mvinch(15, 67) & A_ALTCHARSET));
    assert(screen_has("PLATES"));
    assert(rows[by][bx] != ' ' && (mvinch(by, bx) & A_DIM) && !(mvinch(by, bx) & A_BOLD));
    assert(rows[by + 1][bx + 1] != ' ' && (mvinch(by + 1, bx + 1) & A_DIM));
    reset_loop(&app.g, 0);
    app_paint();
    capture();
    assert(!(mvinch(ry, rc + 1) & A_DIM) && (mvinch(ry, rc + 12) & A_DIM));
    reset_loop(&app.g, 2);      /* 마지막 회차에서 시간이 끝난 뒤 */
    app.back = FAIL;
    app_paint();
    capture();
    assert(!(mvinch(ry, rc + 23) & A_DIM));
    app.back = HOME;

    /* 마지막 회차를 O로 끝내면 시간 종료와 재시작 선택을 함께 표시한다. */
    app.g = g;
    app.save.stage = 1;
    app.storage_ok = 0;
    app.screen = PLAY;
    app_input('O');
    assert(app.screen == FAIL);
    app_paint();
    capture();
    int dc, dr;
    assert(find("T I M E   O V E R", &dc) == 10 && dc == (80 - 17) / 2);
    assert(find("Press to [ENTER]", &dc) == 12 && dc == (80 - 16) / 2);
    assert(!screen_has("SELECT LOOP"));
    app.screen = CLEAR;
    app_paint();
    capture();
    assert(find("C L E A R", &dc) == 10 && dc == (80 - 9) / 2);
    assert(find("Press to [ENTER]", &dc) == 13);
    assert(!screen_has("E C H O") && !screen_has("STAGE CLEAR"));
    app.screen = NOTICE;
    snprintf(app.notice, sizeof app.notice, "%s", APP_REPLAY_DONE);
    app_paint();
    capture();
    const char *done = "R E P L A Y   C O M P L E T E";
    assert(find(done, &dc) == 10 && dc == (80 - (int)strlen(done)) / 2);
    assert(find("Press to [ENTER]", &dc) == 13);
    assert(!screen_has("E C H O") && !screen_has("ENTER CONTINUE"));
    app.screen = CHOICE;
    app.pick = 1;
    app_paint();
    capture();
    assert(find("S T A G E   1", &dc) == 7 && dc == (80 - 13) / 2);
    assert(find("[1] RESTART", &dc) == 10 && dc == (80 - 11) / 2);
    assert(!screen_has("CONTINUE"));
    assert(find("[2] REPLAY", &dr) == 12 && dr == dc);      /* 왼쪽 정렬 */
    assert(find("[ESC] BACK", &dc) == 15 && dc == (80 - 10) / 2);
    assert(!screen_has("E C H O") && !screen_has("PLAY FROM LOOP"));
    app.screen = FAIL;

    /* 대기 중에는 맵을 가리지 않고 시간 대신 시작 키를 상단에 표시한다. */
    reset_loop(&app.g, 0);
    app.screen = READY;
    app.storage_ok = 1;
    app_paint();
    capture();
    assert(find("[ENTER] START", &col) == 0 && col == (80 - 13) / 2);
    assert(!screen_has("15:00") && screen_has("PLATES") && screen_has("PLAYER"));
    assert(pair_at(app.g.actor[0], app.g.m) == cp);
    app_input('\n');
    assert(app.screen == PLAY && app.g.tick == 0);
    app_paint();
    capture();
    assert(find("15:00", &col) == 0 && col == (80 - 5) / 2);

    app.screen = SPLASH;
    app.splash_elapsed = APP_SPLASH_MS/2;
    app_paint();
    capture();
    assert(screen_has("STARTING 50%") && screen_has("E C H O   L O O P"));
    assert(!screen_has("SKIP") && !screen_has("PLATES"));
    /* 게이지 영역을 제외한 로고 안에서도 문자 블록이 이동한다. */
    char logo_before[12][81];
    memcpy(logo_before,rows,sizeof logo_before);
    app.splash_elapsed = 700;
    app_paint();
    capture();
    assert(memcmp(logo_before,rows,sizeof logo_before) != 0);
    app.splash_elapsed = APP_SPLASH_MS;
    app_paint();
    capture();
    assert(screen_has("READY 100%"));

    endwin();
    delscreen(scr);
    fclose(out);
    fclose(in);
    puts("PASS: status bar, plates, gates, legend, echo colors.");
    return 0;
}
