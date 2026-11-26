#define _XOPEN_SOURCE 700
#include "render.h"

#include <curses.h>
#include <stdio.h>
#include <string.h>
#include <wchar.h>

/* 터미널에서 1칸으로 그릴 수 있으면 기호, 아니면 대체 문자 */
static const char *glyph(wchar_t wc, const char *symbol, const char *fallback)
{
    return wcwidth(wc) == 1 ? symbol : fallback;
}

void draw_field(const Game *g, const char *hint, int rw)
{
    int oy = (LINES - 24) / 2, ox = (COLS - 80) / 2;
    const Map *m = g->m;

    attron(COLOR_PAIR(1) | A_BOLD);
    mvprintw(oy, ox, "ECHO LOOP   /   STAGE %02d   %s", m->id, m->name);
    attroff(A_BOLD);
    mvprintw(oy + 1, ox, "LOOP %d/%d     TIME %04.1fs     REWINDS %d",
             g->round + 1, m->max, (m->limit - g->tick) / 10.0, rw);
    mvhline(oy + 2, ox, ACS_HLINE, 80);

    int y0 = oy + 3 + (18 - m->h) / 2, x0 = ox + 20 + (60 - m->w) / 2;
    for (int y = 0; y < m->h; y++) {
        for (int x = 0; x < m->w; x++) {
            char c = m->tile[y][x];
            const char *sym = ".";
            int color = 1, extra = A_DIM;

            if (c == '#') {
                sym = glyph(L'░', "░", "#");
                color = 8;
                extra = 0;
            } else if (c == '!') {
                sym = glyph(L'⚑', "⚑", "G");
                color = 6;
                extra = A_BOLD;
            } else if (c >= 'A' && c < 'A' + PLATES) {
                int open = g->open[c - 'A'];
                sym = open ? glyph(L'☐', "☐", "/") : glyph(L'☒', "☒", "X");
                color = open ? 6 : 5;
                extra = A_BOLD;
            } else if (c >= 'a' && c < 'a' + PLATES) {
                int j = c - 'a';
                if (!g->charge[j])
                    sym = glyph(L'◌', "◌", "o");
                else if (g->charge[j] >= m->required[j])
                    sym = glyph(L'◉', "◉", "O");
                else
                    sym = glyph(L'◍', "◍", "*");
                color = g->charge[j] ? 6 : 7;
                extra = A_BOLD;
            }

            /* 회차 순으로 그려서 지금의 플레이어가 가장 위에 보이게 */
            for (int i = 0; i <= g->round; i++) {
                if (g->actor[i].x == x && g->actor[i].y == y) {
                    static const int echo_color[] = {1, 3, 4, 5};
                    sym = i == g->round ? glyph(L'☻', "☻", "@") : glyph(L'⬦', "⬦", "e");
                    color = i == g->round ? 2 : echo_color[i];
                    extra = A_BOLD;
                }
            }
            attrset(COLOR_PAIR(color) | extra);
            mvaddstr(y0 + y, x0 + x, sym);
        }
    }

    attrset(COLOR_PAIR(1) | A_BOLD);
    mvaddstr(oy + 5, ox, "CIRCUIT");
    attrset(COLOR_PAIR(2));
    for (int j = 0; j < m->np; j++) {
        mvprintw(oy + 7 + j * 2, ox, "PLATE %c  [%s]", 'A' + j,
                 g->charge[j] >= m->required[j] ? "ON " : "OFF");
        mvprintw(oy + 8 + j * 2, ox, "  %.1f / %.1fs", g->charge[j] / 10., m->required[j] / 10.);
    }
    mvprintw(oy + 16, ox, "GATE A  %s", g->open[0] ? "OPEN" : "CLOSED");

    attrset(COLOR_PAIR(1));
    mvhline(oy + 20, ox, ACS_HLINE, 80);
    mvprintw(oy + 21, ox, "%s PLAYER    %s ECHO    %s EXIT    |    Hold every plate to open gate A",
             glyph(L'☻', "☻", "@"), glyph(L'⬦', "⬦", "e"), glyph(L'⚑', "⚑", "G"));
    attrset(COLOR_PAIR(2));
    mvaddstr(oy + 22, ox, "MOVE WASD/QEZC   REWIND T   QUIT ESC");
    attrset(COLOR_PAIR(7) | A_BOLD);
    mvaddnstr(oy + 23, ox, hint, 79);
    attrset(A_NORMAL);
}
