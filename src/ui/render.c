#define _XOPEN_SOURCE 700
#include "render.h"
#include "app.h"
#include "sim.h"

#include <curses.h>
#include <stdio.h>
#include <string.h>
#include <wchar.h>

/* 색 번호 (src/core/term.c 의 init_pair 순서) */
enum {
    C_CYAN = 1, C_WHITE, C_MAGENTA, C_BLUE, C_RED, C_GREEN, C_YELLOW, C_WALL
};

/* Echo 색: 1회차 청록, 2회차 자홍, 3회차 파랑, 4회차 빨강 */
static const int echo_color[ROUNDS - 1] = {C_CYAN, C_MAGENTA, C_BLUE, C_RED};

/* 터미널에서 1칸으로 그릴 수 있으면 기호, 아니면 대체 문자 */
static const char *glyph(wchar_t wc, const char *symbol, const char *fallback)
{
    return wcwidth(wc) == 1 ? symbol : fallback;
}

const char *difficulty_stars(int level)
{
    static char text[LEVELS * 4];
    text[0] = '\0';
    for (int i = 0; i < LEVELS; i++)
        strcat(text, i < level ? glyph(L'★', "★", "*") : glyph(L'☆', "☆", "-"));
    return text;
}

static int plate_on(const Game *g, int j)
{
    return g->charge[j] >= g->m->required[j];
}

/* 80칸 영역의 오른쪽 끝에 맞춘다. */
static void right(int y, int ox, const char *s)
{
    mvaddstr(y, ox + 80 - (int)strlen(s), s);
}

/* 상단 2줄: 왼쪽 스테이지 번호, 가운데 남은 시간(초:1/100초), 오른쪽 되돌리기 횟수와 회차 */
static void draw_status(const Game *g, int oy, int ox, int rewinds)
{
    const Map *m = g->m;
    char text[40];
    int left = m->limit - g->tick;
    if (left < 0)
        left = 0;

    attrset(COLOR_PAIR(C_CYAN) | A_BOLD);
    mvprintw(oy, ox, "STAGE %d", m->id);
    /* 초:1/100초. 한 틱이 0.1초라 뒤 두 자리는 10 단위로 바뀐다. */
    if (app.screen == READY)
        snprintf(text, sizeof text, "[ENTER] START");
    else if (app.screen == REWIND)
        snprintf(text, sizeof text, "PAUSE");
    else
        snprintf(text, sizeof text, "%02d:%02d", left / 10 % 100, left % 10 * 10);
    mvaddstr(oy, ox + (80 - (int)strlen(text)) / 2, text);
    attrset(COLOR_PAIR(C_CYAN));
    snprintf(text, sizeof text, "REWIND %d     LOOP %d/%d", rewinds, g->round + 1, m->max);
    right(oy, ox, text);
    mvhline(oy + 2, ox, ACS_HLINE, 80);
}

/* 왼쪽 패널: 발판마다 ON/OFF와 연결된 문, 그 아래 문마다 OPEN/CLOSED */
static void draw_panel(const Game *g, int oy, int ox)
{
    const Map *m = g->m;
    int used[PLATES] = {0};

    attrset(COLOR_PAIR(C_CYAN) | A_BOLD);
    mvaddstr(oy + 4, ox, "PLATES");
    for (int j = 0; j < m->np; j++) {
        int on = plate_on(g, j);
        attrset(COLOR_PAIR(on ? C_GREEN : C_WHITE) | (on ? A_BOLD : 0));
        if (m->generator.x && m->gate[j] == 'C' - 'A') {
            const int number[PLATES] = {0, 0, 1, 0, 2, 3};
            mvprintw(oy + 5 + j, ox, " c%d %-3s  > C", number[j], on ? "ON" : "OFF");
        } else
            mvprintw(oy + 5 + j, ox, " %c  %-3s  > %c", 'a' + j, on ? "ON" : "OFF", 'A' + m->gate[j]);
        used[m->gate[j]] = 1;
    }

    int row = oy + 6 + m->np;
    attrset(COLOR_PAIR(C_CYAN) | A_BOLD);
    mvaddstr(row++, ox, "GATES");
    for (int d = 0; d < PLATES; d++) {
        if (!used[d])
            continue;
        attrset(COLOR_PAIR(g->open[d] ? C_GREEN : C_RED) | A_BOLD);
        mvprintw(row++, ox, " %c  %s", 'A' + d, g->open[d] ? "OPEN" : "CLOSED");
    }
    if (m->generator.x) {
        attrset(COLOR_PAIR(C_YELLOW) | A_BOLD);
        if (g->tick < g->power_until)
            mvprintw(row, ox, "F ON   %2dt", g->power_until - g->tick);
        else if (g->tick < g->ready_at)
            mvprintw(row, ox, "F COOL %2dt", g->ready_at - g->tick);
        else
            mvaddstr(row, ox, "F READY");
    }
}

/* 시작 위치를 알려 줄 다음 회차(0부터). 5초가 지났거나 마지막 회차, 리플레이면 0 */
static int next_round(const Game *g)
{
    if (app.screen == REPLAY || g->tick >= NEXT_START_TICKS || g->round + 1 >= g->m->max)
        return 0;
    return g->round + 1;
}

/* 맵 한 칸의 기호와 색 */
static void draw_tile(const Game *g, int x, int y, int sy, int sx)
{
    char c = g->m->tile[y][x];
    const char *sym = ".";
    int color = C_WHITE, extra = A_DIM;

    if (c == '#') {
        sym = glyph(L'░', "░", "#");
        color = C_WALL;
        extra = 0;
    } else if (c == '&') {
        sym = "F";
        color = g->tick < g->power_until ? C_GREEN : C_YELLOW;
        extra = A_BOLD;
    } else if (c == '!') {
        sym = glyph(L'⚑', "⚑", "G");
        color = C_GREEN;
        extra = A_BOLD;
    } else if (c >= 'A' && c < 'A' + PLATES) {
        int open = g->open[c - 'A'];
        sym = open ? glyph(L'☐', "☐", "/") : glyph(L'☒', "☒", "X");
        color = open ? C_GREEN : C_RED;
        extra = A_BOLD;
    } else if (c >= 'a' && c < 'a' + PLATES) {
        int j = c - 'a';
        if (!g->charge[j])
            sym = glyph(L'◌', "◌", "o");
        else if (plate_on(g, j))
            sym = glyph(L'◉', "◉", "O");
        else
            sym = glyph(L'◍', "◍", "*");
        color = g->charge[j] ? C_GREEN : C_WHITE;
        extra = A_BOLD;
    }

    /* 바닥에 놓인 상자. 든 상자는 든 사람 아래에 가려지므로 그리지 않는다. */
    for (int b = 0; b < g->m->nb; b++) {
        if (!g->held[b] && g->box[b].x == x && g->box[b].y == y) {
            sym = glyph(L'▣', "▣", "$");
            color = C_YELLOW;
            extra = A_BOLD;
        }
    }

    /* 회차 순으로 덮어써서 지금의 플레이어가 가장 위, 그다음 최근 Echo */
    for (int i = 0; i <= g->round; i++) {
        if (g->actor[i].x == x && g->actor[i].y == y) {
            if (i == g->round) {
                sym = glyph(L'☻', "☻", "@");
                color = C_WHITE;
            } else {
                sym = glyph(L'⬦', "⬦", "e");
                color = echo_color[i];
            }
            extra = A_BOLD;
        }
    }

    /* 다음 회차의 시작 칸: 비어 있으면 회차 번호, 무엇이 있으면 그 기호를 뒤집어 보여 준다. */
    int next = next_round(g);
    char digit[2] = {(char)('1' + next), 0};
    if (next) {
        Pos p = start_of(g->m, next);
        if (p.x == x && p.y == y) {
            if (strcmp(sym, ".") == 0) {
                sym = digit;
                color = C_YELLOW;
            }
            extra = A_BOLD | A_REVERSE;
        }
    }
    attrset(COLOR_PAIR(color) | extra);
    mvaddstr(sy, sx, sym);
}

/* 80칸 영역에서 width칸짜리 문구가 가운데에 오는 열 */
static int middle(int ox, size_t width)
{
    return width < 80 ? ox + (80 - (int)width) / 2 : ox;
}

/* 맵 가운데에 창을 연다. 창 안의 맵은 흐리게 둔다. */
static void draw_window(int oy, int ox)
{
    /* 왼쪽 목록(12칸)을 자르지 않는 폭 */
    int top = oy + 7, bottom = oy + 15, left = ox + 12, right = ox + 67;

    /* 터미널은 반투명을 쓸 수 없어 창 안의 글자를 흐리게 한다. 색과 선 문자는 그대로 둔다. */
    for (int row = top + 1; row < bottom; row++) {
        for (int col = left + 1; col < right; col++) {
            chtype ch = mvinch(row, col);
            attr_t keep = ch & A_ATTRIBUTES & ~(A_BOLD | A_COLOR);
            mvchgat(row, col, 1, keep | A_DIM, (short)PAIR_NUMBER(ch), NULL);
        }
    }

    attrset(COLOR_PAIR(C_CYAN));
    mvhline(top, left + 1, ACS_HLINE, right - left - 1);
    mvhline(bottom, left + 1, ACS_HLINE, right - left - 1);
    mvvline(top + 1, left, ACS_VLINE, bottom - top - 1);
    mvvline(top + 1, right, ACS_VLINE, bottom - top - 1);
    mvaddch(top, left, ACS_ULCORNER);
    mvaddch(top, right, ACS_URCORNER);
    mvaddch(bottom, left, ACS_LLCORNER);
    mvaddch(bottom, right, ACS_LRCORNER);
}

/* 되돌리기 창: 전체 회차. 돌아갈 수 있는 회차(지금 회차까지)는 흰색, 그 뒤는 회색 */
static void draw_rewind(const Game *g, int oy, int ox)
{
    int n = g->m->max, width = n * 11 - 3;     /* "[LOOP 1]" 8칸, 사이 3칸 */
    int y = oy + 11, x = ox + (80 - width) / 2;

    draw_window(oy, ox);
    mvhline(y, x - 1, ' ', width + 2);         /* 번호가 읽히도록 그 줄만 비운다. */
    for (int i = 0; i < n; i++) {
        attrset(COLOR_PAIR(C_WHITE) | (i <= g->round ? A_BOLD : A_DIM));
        mvprintw(y, x + i * 11, "[LOOP %d]", i + 1);
    }
    attrset(A_NORMAL);
}

/* 시간 종료 창: 큰 제목(터미널에서는 띄어 쓴 굵은 글자)과 Enter 안내 */
static void draw_time_over(int oy, int ox)
{
    draw_window(oy, ox);
    attrset(COLOR_PAIR(C_WHITE));
    for (int row = oy + 9; row <= oy + 13; row++)
        mvhline(row, middle(ox, 27), ' ', 27);     /* 글자가 읽히도록 가운데를 비운다. */
    mvaddstr(oy + 12, middle(ox, strlen("Press to [ENTER]")), "Press to [ENTER]");
    attrset(COLOR_PAIR(C_YELLOW) | A_BOLD);
    mvaddstr(oy + 10, middle(ox, strlen("T I M E   O V E R")), "T I M E   O V E R");
    attrset(A_NORMAL);
}

void draw_field(const Game *g, const char *hint, int rewinds)
{
    int oy = (LINES - 24) / 2, ox = (COLS - 80) / 2;
    const Map *m = g->m;

    draw_status(g, oy, ox, rewinds);
    draw_panel(g, oy, ox);

    /* 맵은 오른쪽 60칸 영역 가운데 */
    int y0 = oy + 3 + (18 - m->h) / 2, x0 = ox + 20 + (60 - m->w) / 2;
    for (int y = 0; y < m->h; y++)
        for (int x = 0; x < m->w; x++)
            draw_tile(g, x, y, y0 + y, x0 + x);

    attrset(COLOR_PAIR(C_CYAN));
    mvhline(oy + 20, ox, ACS_HLINE, 80);
    /* 상자가 있는 맵에서만 상자 범례와 K 안내를 보인다. */
    int boxes = m->nb > 0, next = next_round(g);
    size_t width = strlen("@ PLAYER   ::   e ECHO   ::   G EXIT");
    if (boxes)
        width += strlen("   ::   $ BOX");
    if (next)
        width += strlen("   ::   2 NEXT START");
    mvprintw(oy + 21, middle(ox, width),
             "%s PLAYER   ::   %s ECHO   ::   %s EXIT%s%s",
             glyph(L'☻', "☻", "@"), glyph(L'⬦', "⬦", "e"), glyph(L'⚑', "⚑", "G"),
             boxes ? "   ::   " : "", boxes ? glyph(L'▣', "▣ BOX", "$ BOX") : "");
    if (next) {
        addstr("   ::   ");
        attrset(COLOR_PAIR(C_YELLOW) | A_BOLD | A_REVERSE);
        printw("%d", next + 1);
        attrset(COLOR_PAIR(C_CYAN));
        addstr(" NEXT START");
    }
    /* 리플레이 재생에는 하단의 키 설명을 두지 않는다. */
    if (app.screen != REPLAY) {
        attrset(COLOR_PAIR(C_WHITE));
        /* 되돌리기 화면의 Esc는 취소, 그 밖의 게임 화면에서는 스테이지 선택 */
        char keys[128];
        snprintf(keys, sizeof keys, "[WASD] MOVE   [ENTER] START   [P] REWIND   [O] END LOOP   [ESC] %s%s",
                 app.screen == REWIND ? "CANCEL" : "STAGES", g->m->generator.x ? " [K] POWER" : boxes ? "   [K] BOX" : "");
        mvaddstr(oy + 22, middle(ox, strlen(keys)), keys);
        attrset(COLOR_PAIR(C_YELLOW) | A_BOLD);
        mvaddnstr(oy + 23, middle(ox, strlen(hint)), hint, 79);
    }
    attrset(A_NORMAL);
    if (app.screen == REWIND)
        draw_rewind(g, oy, ox);
    else if (app.screen == FAIL)
        draw_time_over(oy, ox);
}
