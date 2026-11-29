#include "sim.h"

#include <string.h>

static int same(Pos a, Pos b)
{
    return a.x == b.x && a.y == b.y;
}

Pos start_of(const Map *m, int r)
{
    return m->round_start[r].x ? m->round_start[r] : m->start;
}

void reset_loop(Game *g, int r)
{
    g->round = r;
    g->tick = 0;
    g->power_until = g->ready_at = 0;
    g->won = 0;
    /* Echo는 자기가 녹화된 회차의 시작 위치에서 다시 출발한다. */
    for (int i = 0; i <= r; i++)
        g->actor[i] = start_of(g->m, i);
    for (int b = 0; b < BOXES; b++) {
        g->box[b] = b < g->m->nb ? g->m->box[b] : (Pos){0, 0};
        g->held[b] = 0;
    }
    memset(g->charge, 0, sizeof g->charge);
    memset(g->plate_since, 0, sizeof g->plate_since);
    memset(g->open, 0, sizeof g->open);
    for (int i = r; i < ROUNDS; i++)
        g->track[i].n = 0;
}

int is_action(int c)
{
    return c && strchr(".wasdk", c) != NULL;
}

/* 맵 밖, 벽, 닫힌 문이면 막힘 */
static int blocked(const Game *g, int x, int y)
{
    if (x < 0 || y < 0 || x >= g->m->w || y >= g->m->h)
        return 1;
    char c = g->m->tile[y][x];
    return c == '#' || (c >= 'A' && c < 'A' + PLATES && !g->open[c - 'A']);
}

/* 놓여 있는 상자 중 p에 있는 것, 없으면 -1 */
static int box_at(const Game *g, Pos p)
{
    for (int b = 0; b < g->m->nb; b++)
        if (!g->held[b] && same(g->box[b], p))
            return b;
    return -1;
}

/* K: 들고 있으면 지금 칸에 내려놓고(다른 상자가 없을 때), 아니면 지금 칸의 상자를 든다. */
static void use_box(Game *g, int i)
{
    Pos p = g->actor[i];
    for (int b = 0; b < g->m->nb; b++) {
        if (g->held[b] == i + 1) {
            if (box_at(g, p) < 0) {
                g->held[b] = 0;
                g->box[b] = p;
            }
            return;
        }
    }
    int b = box_at(g, p);
    if (b >= 0)
        g->held[b] = i + 1;
}

static void move_actor(Game *g, int i, char c)
{
    static const char keys[] = "wasd";
    static const int dx[] = {0, -1, 0, 1};
    static const int dy[] = {-1, 0, 1, 0};
    if (!c)
        return;
    if (c == 'k') {
        if (g->m->generator.x && same(g->actor[i], g->m->generator)) {
            if (g->tick >= g->ready_at) {
                g->power_until = g->tick + 40;
                g->ready_at = g->power_until + 20;
                for (int j = 0; j < g->m->np; j++)
                    if (g->m->gate[j] == 'C' - 'A') g->plate_since[j] = 0;
            }
        } else {
            use_box(g, i);
        }
        return;
    }
    const char *k = strchr(keys, c);
    if (!k)
        return;
    int x = g->actor[i].x + dx[k - keys], y = g->actor[i].y + dy[k - keys];
    if (blocked(g, x, y))
        return;
    g->actor[i] = (Pos){x, y};
    for (int b = 0; b < g->m->nb; b++)
        if (g->held[b] == i + 1)
            g->box[b] = g->actor[i];
}

void step(Game *g, Action player, const Action echo[])
{
    if (g->won || g->tick >= g->m->limit)
        return;
    int r = g->round;

    /* ① 지금의 플레이어 ② Echo (회차 순) */
    move_actor(g, r, player);
    for (int i = 0; i < r; i++)
        move_actor(g, i, echo[i]);

    /* ③ 발판·문 */
    int needed[PLATES] = {0}, active[PLATES] = {0}, occupied[PLATES] = {0};
    int recent[PLATES] = {0};
    for (int j = 0; j < g->m->np; j++) {
        int on = 0;
        for (int i = 0; i <= r; i++)
            on |= same(g->actor[i], g->m->plate[j]);
        on |= box_at(g, g->m->plate[j]) >= 0;
        if (!on)
            g->plate_since[j] = 0;
        else if (!g->plate_since[j])
            g->plate_since[j] = g->tick + 1;
        if (on && g->tick + 1 - g->plate_since[j] <= C_SYNC_TICKS)
            recent[g->m->gate[j]]++;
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
    for (int b = 0; b < g->m->nb; b++) {
        char tile = g->m->tile[g->box[b].y][g->box[b].x];
        if (tile >= 'A' && tile < 'A' + PLATES)
            occupied[tile - 'A'] = 1;
    }
    if (!g->m->generator.x || g->tick < g->power_until) {
        for (int d = 0; d < PLATES; d++) {
            int pressed = needed[d] && active[d] == needed[d];
            /* C문은 세 발판에 모두 올라서고, 첫 도착 후 3틱 이내일 때 열린다. */
            if (g->m->generator.x && d == 'C' - 'A' && !g->open[d])
                pressed = pressed && recent[d] == needed[d];
            g->open[d] = pressed || occupied[d];
        }
    }

    /* ④ 출구 도착 (지금의 플레이어만) */
    g->won = same(g->actor[r], g->m->goal);
    g->tick++;
}
