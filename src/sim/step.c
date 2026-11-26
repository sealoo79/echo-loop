#include "sim.h"

#include <string.h>

static int same(Pos a, Pos b)
{
    return a.x == b.x && a.y == b.y;
}

void reset_loop(Game *g, int r)
{
    g->round = r;
    g->tick = 0;
    g->won = 0;
    for (int i = 0; i <= r; i++)
        g->actor[i] = g->m->start;
    memset(g->charge, 0, sizeof g->charge);
    memset(g->open, 0, sizeof g->open);
    for (int i = r; i < ROUNDS; i++)
        g->track[i].n = 0;
}

int is_action(int c)
{
    return c && strchr(".wasdqezck", c) != NULL;
}

/* 맵 밖, 벽, 닫힌 문이면 막힘 */
static int blocked(const Game *g, int x, int y)
{
    if (x < 0 || y < 0 || x >= g->m->w || y >= g->m->h)
        return 1;
    char c = g->m->tile[y][x];
    return c == '#' || (c >= 'A' && c < 'A' + PLATES && !g->open[c - 'A']);
}

static void move_actor(Game *g, int i, char c)
{
    static const char keys[] = "wasdqezc";
    static const int dx[] = {0, -1, 0, 1, -1, 1, -1, 1};
    static const int dy[] = {-1, 0, 1, 0, -1, -1, 1, 1};
    if (!c)
        return;
    const char *k = strchr(keys, c);
    if (!k)
        return;
    int x = g->actor[i].x, y = g->actor[i].y;
    int a = dx[k - keys], b = dy[k - keys];
    /* 대각선은 가로·세로 이웃 중 하나라도 막혀 있으면 이동하지 않음 */
    if (blocked(g, x + a, y + b) || (a && b && (blocked(g, x + a, y) || blocked(g, x, y + b))))
        return;
    g->actor[i] = (Pos){x + a, y + b};
}

void step(Game *g, char c)
{
    if (g->won || g->tick >= g->m->limit)
        return;
    int r = g->round, t = g->tick;
    g->track[r].keys[t] = c;
    g->track[r].n = t + 1;

    /* ① 지금의 플레이어 ② Echo (회차 순) */
    move_actor(g, r, c);
    for (int i = 0; i < r; i++)
        move_actor(g, i, g->track[i].keys[t]);

    /* ③ 발판·문 */
    int needed[PLATES] = {0}, active[PLATES] = {0}, occupied[PLATES] = {0};
    for (int j = 0; j < g->m->np; j++) {
        int on = 0;
        for (int i = 0; i <= r; i++)
            on |= same(g->actor[i], g->m->plate[j]);
        if (!on)
            g->charge[j] = 0;
        else if (g->charge[j] < g->m->required[j])
            g->charge[j]++;
        int d = g->m->gate[j];
        needed[d]++;
        active[d] += g->charge[j] >= g->m->required[j];
    }
    for (int i = 0; i <= r; i++) {
        Pos p = g->actor[i];
        char tile = g->m->tile[p.y][p.x];
        if (tile >= 'A' && tile < 'A' + PLATES)
            occupied[tile - 'A'] = 1;
    }
    for (int d = 0; d < PLATES; d++)
        g->open[d] = (needed[d] && active[d] == needed[d]) || occupied[d];

    /* ④ 출구 도착 (지금의 플레이어만) */
    g->won = same(g->actor[r], g->m->goal);
    g->tick++;
}
