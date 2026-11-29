#define _POSIX_C_SOURCE 200809L
#include "app.h"
#include "input.h"
#include "render.h"
#include "sim.h"

#include <curses.h>
#include <stdio.h>

/* 80x24 영역 기준 (y, x) 위치에 문자열 */
static void line(int y, int x, const char *s)
{
    mvaddnstr((LINES - 24) / 2 + y, (COLS - 80) / 2 + x, s, 79 - x);
}

static void paint_menu(void)
{
    char buf[100];
    attrset(COLOR_PAIR(1) | A_BOLD);
    line(3, 6, "E C H O   L O O P");
    attrset(COLOR_PAIR(2));

    switch (app.screen) {
    case HOME:
        line(6, 6, "A time-loop puzzle");
        line(9, 6, "[1]  NEW GAME");
        if (app.exists) {
            line(11, 6, "[2]  CONTINUE");
            line(13, 6, "[3]  LOAD");
            if (app.save.finished)
                line(15, 6, "[4]  REPLAY");
        }
        line(19, 6, "Hold a plate in one loop. Let your Echo hold it in the next.");
        line(21, 6, "Use a number to choose.   ESC QUIT");
        break;
    case LOAD:
        line(6, 6, app.back == REPLAY ? "REPLAY ARCHIVE" : "STAGE SELECT");
        for (int i = 0; i < 5; i++) {
            int clear = i < app.save.finished;
            const char *status = clear ? "CLEAR"
                                 : i == app.save.finished && app.back != REPLAY ? "READY"
                                                                                 : "LOCKED";
            snprintf(buf, sizeof buf, "[%d] %-16s  LEVEL %d   %-7s   REWINDS %d",
                     i + 1, app.maps[i].name, i + 1, status, app.save.rewinds[i]);
            line(8 + i * 2, 6, buf);
        }
        line(20, 6, "ESC BACK");
        break;
    case CHOICE:
        line(9, 6, "[1] PLAY FROM LOOP 1     [2] REPLAY     ESC BACK");
        break;
    case NOTICE:
        line(10, 6, app.notice);
        line(15, 6, "ENTER CONTINUE");
        break;
    case NEWCHECK:
        line(10, 6, "REPLACE SAVED GAME? (Y/N)");
        break;
    case BAD:
        line(10, 6, "SAVE FILE CORRUPTED - START NEW GAME? (Y/N)");
        break;
    case QUIT:
        line(10, 6, "QUIT? (Y/N)");
        break;
    case CLEAR:
        line(9, 6, "STAGE CLEAR");
        line(13, 6, "ENTER NEXT STAGE");
        break;
    case ENDING: {
        int total = 0;
        line(6, 6, "ALL STAGES CLEAR");
        for (int i = 0; i < 5; i++) {
            snprintf(buf, sizeof buf, "%02d  %-16s  REWINDS %d",
                     i + 1, app.maps[i].name, app.save.rewinds[i]);
            line(8 + i * 2, 6, buf);
            total += app.save.rewinds[i];
        }
        snprintf(buf, sizeof buf, "TOTAL REWINDS %d    /    ENTER EXIT", total);
        line(20, 6, buf);
        break;
    }
    default:
        break;
    }
}

void app_paint(void)
{
    erase();
    if (LINES < 24 || COLS < 80) {
        mvaddnstr(0, 0, "RESIZE TERMINAL TO 80x24", COLS);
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
        hint = "ENTER START   /   ESC QUIT";
        break;
    case REWIND:
        snprintf(buf, sizeof buf, "SELECT LOOP 1-%d   /   ESC CANCEL", app.g.round + 1);
        hint = buf;
        break;
    case FAIL:
        snprintf(buf, sizeof buf, "TIME OVER / RESTART: SELECT LOOP 1-%d / ESC QUIT", app.g.round + 1);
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
    else
        paint_menu();

    if (!app.storage_ok) {
        attrset(COLOR_PAIR(5) | A_BOLD);
        line(2, 2, "SAVE WRITE FAILED - PLAYING WITHOUT AUTOSAVE");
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
        else if (event == 1 || (app.screen == PLAY && is_action(key)))
            app_key_down(key);
        return;
    }
    /* 일반 문자는 뗌 신호가 없으므로 누르고 있는 상태로 두지 않는다. */
    app_input(common_key(c));
}
