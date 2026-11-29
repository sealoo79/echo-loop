#define _POSIX_C_SOURCE 200809L
#include "app.h"
#include "input.h"
#include "render.h"
#include "sim.h"

#include <curses.h>
#include <stdio.h>
#include <string.h>

/* 터미널 전체를 쓰는 메뉴: 테두리를 두르고, 제목은 위, 안내는 아래, 목록은 가운데 */
typedef struct {
    const char *head[2];    /* 제목, 부제 */
    const char *item[5];    /* 목록 (왼쪽 정렬해서 한 덩어리로 가운데) */
    const char *foot[2];    /* 아래쪽 안내 */
    int items;
} FullMenu;

static void center(int y, const char *s)
{
    int x = (COLS - (int)strlen(s)) / 2;
    mvaddnstr(y, x < 1 ? 1 : x, s, COLS - 2);
}

/* 80x24 영역의 y번째 줄 가운데에 문자열 */
static void line(int y, const char *s)
{
    center((LINES - 24) / 2 + y, s);
}

static void paint_full(const FullMenu *m)
{
    attrset(COLOR_PAIR(1));
    box(stdscr, 0, 0);

    int top = LINES / 5;
    attrset(COLOR_PAIR(1) | A_BOLD);
    center(top, m->head[0]);
    attrset(COLOR_PAIR(2));
    if (m->head[1])
        center(top + 2, m->head[1]);

    int width = 0;
    for (int i = 0; i < m->items; i++)
        if ((int)strlen(m->item[i]) > width)
            width = (int)strlen(m->item[i]);
    /* 제목과 안내 사이 공간에 맞춰 줄 간격을 넓힌다. */
    int space = LINES - 4 - (top + 4) - 2;
    int gap = m->items > 1 ? space / m->items : 1;
    if (gap > 3)
        gap = 3;
    if (gap < 1)
        gap = 1;
    int y = top + 4 + (space - gap * (m->items - 1)) / 2;
    int x = (COLS - width) / 2;
    for (int i = 0; i < m->items; i++)
        mvaddnstr(y + i * gap, x < 1 ? 1 : x, m->item[i], COLS - 2);

    attrset(COLOR_PAIR(2) | A_DIM);
    for (int i = 0; i < 2; i++)
        if (m->foot[i])
            center(LINES - 4 + i * 2, m->foot[i]);
    attrset(A_NORMAL);
}

static void paint_home(void)
{
    FullMenu m = {{"E C H O   L O O P", "A time-loop puzzle"},
                  {"[1]  NEW GAME"},
                  {"Hold a plate in one loop. Let your Echo hold it in the next.",
                   "Use a number to choose.   ESC QUIT"},
                  1};
    if (app.exists) {
        m.item[m.items++] = "[2]  CONTINUE";
        m.item[m.items++] = "[3]  LOAD";
        if (app.save.finished)
            m.item[m.items++] = "[4]  REPLAY";
    }
    paint_full(&m);
}

/* 스테이지 선택과 리플레이 목록 */
static void paint_stages(void)
{
    static char text[LEVELS][100];
    int replay = app.back == REPLAY;
    FullMenu m = {{"E C H O   L O O P", replay ? "REPLAY ARCHIVE" : "STAGE SELECT"},
                  {0},
                  {"Use a number to choose.   ESC BACK", NULL},
                  LEVELS};
    for (int i = 0; i < LEVELS; i++) {
        const char *status = i < app.save.finished ? "CLEAR" : "LOCKED";
        if (!replay && app.exists && i + 1 == app.save.stage)
            status = "PLAYING";
        else if (!replay && i == app.save.finished)
            status = "READY";
        snprintf(text[i], sizeof text[i], "[%d] %-16s  LEVEL %d   %-7s   REWINDS %d",
                 i + 1, app.maps[i].name, i + 1, status, app.save.rewinds[i]);
        m.item[i] = text[i];
    }
    paint_full(&m);
}

static void paint_menu(void)
{
    char buf[100];
    attrset(COLOR_PAIR(1) | A_BOLD);
    line(3, "E C H O   L O O P");
    attrset(COLOR_PAIR(2));

    switch (app.screen) {
    case CHOICE:
        line(9, "[1] PLAY FROM LOOP 1     [2] REPLAY     ESC BACK");
        break;
    case NOTICE:
        line(10, app.notice);
        line(15, "ENTER CONTINUE");
        break;
    case NEWCHECK:
        line(10, "REPLACE SAVED GAME? (Y/N)");
        break;
    case BAD:
        line(10, "SAVE FILE CORRUPTED - START NEW GAME? (Y/N)");
        break;
    case QUIT:
        line(10, "QUIT? (Y/N)");
        break;
    case CLEAR:
        line(9, "STAGE CLEAR");
        line(13, "ENTER NEXT STAGE");
        break;
    case ENDING: {
        int total = 0;
        line(6, "ALL STAGES CLEAR");
        for (int i = 0; i < 5; i++) {
            snprintf(buf, sizeof buf, "%02d  %-16s  REWINDS %-4d",
                     i + 1, app.maps[i].name, app.save.rewinds[i]);
            line(8 + i * 2, buf);
            total += app.save.rewinds[i];
        }
        snprintf(buf, sizeof buf, "TOTAL REWINDS %d    /    ENTER EXIT", total);
        line(20, buf);
        break;
    }
    default:
        break;
    }
}

static void paint_splash(void)
{
    static const Pos path[] = {
        {0,0},{1,0},{2,0},{3,0},{3,1},{3,2},
        {3,3},{2,3},{1,3},{0,3},{0,2},{0,1}
    };
    int elapsed = app.splash_elapsed;
    int percent = elapsed >= APP_SPLASH_MS ? 100 : elapsed * 100 / APP_SPLASH_MS;
    int oy = (LINES-24)/2, ox = (COLS-40)/2;
    attrset(COLOR_PAIR(8));
    for (int y = 0; y < 4; y++)
        for (int x = 0; x < 4; x++)
            mvaddstr(oy+4+x+y,COLS/2+(x-y)*3-1,"/_/");
    for (int i = 2; i >= 0; i--) {
        int index = (elapsed-250-i*230)/250;
        if (index < 0) index = 0;
        if (index > 9-i*3) index = 9-i*3;
        Pos p = path[index];
        attrset(COLOR_PAIR(i == 0 ? 2 : i == 1 ? 1 : 3) | A_BOLD);
        mvaddstr(oy+4+p.x+p.y,COLS/2+(p.x-p.y)*3-1,"[]");
    }
    attrset(COLOR_PAIR(1) | A_BOLD);
    line(12,"E C H O   L O O P");
    for (int i = 0; i < 20; i++) {
        attrset(COLOR_PAIR(i < percent/5 ? 6 : 8));
        mvaddstr(oy+16,ox+2*i,"# ");
    }
    attrset(COLOR_PAIR(2) | A_BOLD);
    mvaddch(oy+15,ox+39*percent/100,'@');
    char text[40];
    snprintf(text,sizeof text,"%s %d%%",percent == 100 ? "READY" : "STARTING",percent);
    line(19,text);
    attrset(A_NORMAL);
}

void app_paint(void)
{
    erase();
    if (LINES < 24 || COLS < 80) {
        mvaddnstr(0, 0, "RESIZE TERMINAL TO 80x24", COLS);
        refresh();
        return;
    }
    if (app.screen == SPLASH) {
        paint_splash();
        refresh();
        return;
    }

    const char *hint = NULL;
    char buf[80];
    switch (app.screen) {
    case PLAY:
        hint = "LIVE";
        break;
    case READY:
        hint = "ENTER START   /   ESC STAGES";
        break;
    case REWIND:
        snprintf(buf, sizeof buf, "SELECT LOOP 1-%d   /   ESC CANCEL", app.g.round + 1);
        hint = buf;
        break;
    case FAIL:
        snprintf(buf, sizeof buf, "TIME OVER / RESTART: SELECT LOOP 1-%d / ESC STAGES", app.g.round + 1);
        hint = buf;
        break;
    case REPLAY:
        hint = "REPLAY   /   ESC BACK";
        break;
    default:
        break;
    }

    if (hint)
        draw_field(&app.g, hint,
                   app.screen == REPLAY ? app.save.rewinds[app.pick - 1] : app.save.current);
    else if (app.screen == HOME)
        paint_home();
    else if (app.screen == LOAD)
        paint_stages();
    else
        paint_menu();

    if (!app.storage_ok) {
        attrset(COLOR_PAIR(5) | A_BOLD);
        if (app.screen == HOME || app.screen == LOAD)
            center(1, "SAVE WRITE FAILED - PLAYING WITHOUT AUTOSAVE");
        else
            line(2, "SAVE WRITE FAILED - PLAYING WITHOUT AUTOSAVE");
    }
    refresh();
}

/* curses의 Enter 값들을 두 화면 공통 값으로 바꾼다. */
static int common_key(int c)
{
    return c == '\r' || c == KEY_ENTER ? '\n' : c;
}

void app_terminal_key(int c)
{
    /* 확장 키보드 이벤트: 누름(1), 반복(2), 뗌(3) */
    if (c >= EVENT_BASE && c < EVENT_BASE + 384) {
        int n = c - EVENT_BASE, key = common_key(n / 3), event = n % 3 + 1;
        if (event == 3)
            app_key_up(key);
        else if (event == 1 || (app.screen == PLAY && is_action(key) && key != 'k'))
            app_key_down(key);
        return;
    }
    /* 일반 문자는 뗌 신호가 없으므로 누르고 있는 상태로 두지 않는다. */
    app_input(common_key(c));
}
