#include "app.h"
#include "scene.h"

#include <stdio.h>

/* 임시 장면: 맵을 평면 사각형으로 그리고 화면 이름을 쓴다. */

#define CELL 20

static void rect(double x, double y, double w, double h, unsigned color)
{
    double xy[] = {x, y, x + w, y, x + w, y + h, x, y + h};
    gfx_polygon(xy, 4, color);
}

static const char *screen_name(void)
{
    static const char *const names[] = {
        [HOME] = "HOME",       [LOAD] = "LOAD",         [CHOICE] = "CHOICE",
        [READY] = "READY",     [PLAY] = "PLAY",         [REWIND] = "REWIND",
        [FAIL] = "FAIL",       [CLEAR] = "CLEAR",       [ENDING] = "ENDING",
        [QUIT] = "QUIT",       [NEWCHECK] = "NEWCHECK", [BAD] = "BAD",
        [REPLAY] = "REPLAY",   [NOTICE] = "NOTICE",
    };
    return names[app.screen];
}

static unsigned tile_color(const Game *g, char c)
{
    if (c == '#')
        return 0x587487;
    if (c == '!')
        return 0x76f5d6;
    if (c >= 'a' && c < 'a' + PLATES)
        return g->charge[c - 'a'] ? 0x76f5d6 : 0xf5c26c;
    if (c >= 'A' && c < 'A' + PLATES)
        return g->open[c - 'A'] ? 0x2f6f64 : 0xab555e;
    return 0x22394a;
}

static void draw_map(const Game *g)
{
    const Map *m = g->m;
    double x0 = (SCENE_W - m->w * CELL) / 2.0, y0 = 160;

    for (int y = 0; y < m->h; y++)
        for (int x = 0; x < m->w; x++)
            rect(x0 + x * CELL, y0 + y * CELL, CELL - 1, CELL - 1, tile_color(g, m->tile[y][x]));

    /* 회차 순으로 그려 지금의 플레이어가 가장 위에 오게 한다. */
    for (int i = 0; i <= g->round; i++)
        gfx_oval(x0 + g->actor[i].x * CELL + 3, y0 + g->actor[i].y * CELL + 3, CELL - 7,
                 CELL - 7, i == g->round ? 0xffffff : 0xc08cff);
}

void scene_paint(void)
{
    char buf[140];

    rect(0, 0, SCENE_W, SCENE_H, 0x07111d);
    if (app.g.m) {
        const Map *m = app.g.m;
        draw_map(&app.g);
        snprintf(buf, sizeof buf, "STAGE %02d  %s   LOOP %d/%d   TIME %04.1fs", m->id, m->name,
                 app.g.round + 1, m->max, (m->limit - app.g.tick) / 10.0);
        gfx_text(40, 100, 20, 0xeaf5f6, buf, 0);
    }
    gfx_text(40, 60, 32, 0x76f5d6, screen_name(), 1);
    if (app.screen == NOTICE)
        gfx_text(40, 640, 20, 0xeaf5f6, app.notice, 0);
}
