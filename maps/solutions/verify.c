#include "map.h"
#include "sim.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const int rounds[5] = {2, 3, 3, 4, 5};

/* 실제 틱 처리로 플레이어 혼자 도달할 수 있는 상태를 검사한다. */
static void no_solo(const Map *m)
{
    static unsigned char seen[18][60][64];
    static struct { Pos p; int mask, tick; } queue[18*60*64];
    memset(seen, 0, sizeof seen);
    int head = 0, tail = 1;
    queue[0].p = m->start; queue[0].mask = queue[0].tick = 0;
    seen[m->start.y][m->start.x][0] = 1;
    while (head < tail) {
        Pos p = queue[head].p;
        int mask = queue[head].mask, tick = queue[head++].tick;
        if (tick >= m->limit) continue;
        const char *keys = ".wasdk";
        for (int k = 0; keys[k]; k++) {
            Game g = {.m = m};
            reset_loop(&g, 0); g.actor[0] = p; g.tick = tick;
            for (int d = 0; d < PLATES; d++) g.open[d] = (mask >> d) & 1;
            /* 발전소에서는 모든 다른 문을 열어 줘도 혼자서는 C를 열 수 없다. */
            if (m->generator.x) {
                assert(m->nb == 0 && m->gate[2] == 2 && m->gate[4] == 2 && m->gate[5] == 2);
                for (int d = 0; d < PLATES; d++) g.open[d] = d != 2;
            }
            step(&g, keys[k], NULL);
            assert(!g.won);
            int next = 0;
            for (int d = 0; d < PLATES; d++) next |= g.open[d] << d;
            Pos q = g.actor[0];
            if (!seen[q.y][q.x][next]) {
                seen[q.y][q.x][next] = 1;
                assert(tail < 18*60*64);
                queue[tail].p = q; queue[tail].mask = next;
                queue[tail++].tick = g.tick;
            }
        }
    }
}

/* 도착 시점만 옮겨 B 갈림길과 C 동기화 허용 범위를 확인한다. */
static void check_missed_turn(const Game *solution, int actor, int arrival, int offset, int succeeds)
{
    Game g = *solution;
    reset_loop(&g, 4);
    for (int t = 0; t < solution->tick; t++) {
        Action keys[ROUNDS];
        for (int i = 0; i < ROUNDS; i++) keys[i] = solution->track[i].keys[t];
        if (t == arrival) keys[actor] = '.';
        if (t == arrival + offset) keys[actor] = solution->track[actor].keys[arrival];
        step(&g, keys[4], keys);
        if (actor == 4 && t == 115) {
            assert(g.actor[2].x == 18 && g.actor[3].x == 18);
            assert(g.actor[2].y == 5 + offset && g.actor[3].y == 5 + offset);
        }
        if (!succeeds) assert(!g.open[2] && !g.won);
    }
    assert(g.won == succeeds);
}

int main(void)
{
    for (int id = 1; id <= LEVELS; id++) {
        Map m;
        assert(read_map(&m, id));
        assert(m.limit == (id < 3 ? 150 : id < 5 ? 200 : 250));
        assert((m.max == (int[]){2,3,3,4,5}[id-1]));
        for (int y = 0; y < m.h; y++)
            for (int x = 0; x < m.w; x++)
                if (!x || !y || x == m.w-1 || y == m.h-1) assert(m.tile[y][x] == '#');
        for (int p = 0; p < m.np; p++) assert(m.required[p] == 1);
        char path[80];
        snprintf(path, sizeof path, "maps/solutions/%d.txt", id);
        FILE *in = fopen(path, "r"); assert(in);
        Game g = {.m = &m};
        char line[TICKS+3];
        int r = 0;
        while (fgets(line, sizeof line, in)) {
            int n = (int)strcspn(line, "\n");
            assert(line[n] == '\n' && n > 0 && n <= m.limit && r < m.max);
            reset_loop(&g, r);
            memcpy(g.track[r].keys, line, (size_t)n);
            g.track[r].n = n;
            for (int t = 0; t < n; t++) {
                assert(is_action(line[t]) && !g.won);
                Action echo[ROUNDS - 1];
                for (int i = 0; i < r; i++)
                    echo[i] = g.track[i].keys[t];
                step(&g, line[t], echo);
                /* 3번: 같은 입력이 녹화 때는 닫힌 A 앞에 막히고, 3회차에는 B가 열린 만큼만 나아가 c에 멈춘다. */
                if (id == 3 && t == 68) {
                    if (r == 0) assert(g.actor[0].x == 4 && g.actor[0].y == 6);
                    if (r == 2) assert(g.actor[0].x == 12 && g.actor[0].y == 11);
                }
            }
            if (r + 1 < rounds[id-1]) assert(!g.won && g.tick == m.limit);
            r++;
        }
        assert(!ferror(in) && fclose(in) == 0);
        assert(r == rounds[id-1] && g.won);
        if (id == 5) {
            for (int offset = -1; offset <= 1; offset += 2) {
                check_missed_turn(&g, 4, 110, offset, 0);
            }
            for (int offset = -4; offset <= 4; offset++) {
                if (!offset) continue;
                check_missed_turn(&g, 1, 122, offset, abs(offset) <= C_SYNC_TICKS);
            }
            for (int missing = 0; missing < 4; missing++) {
                Game probe = g;
                reset_loop(&probe, 4);
                for (int t = 0; t < g.tick; t++) {
                    Action echo[ROUNDS - 1];
                    for (int i = 0; i < 4; i++)
                        echo[i] = i == missing ? '.' : g.track[i].keys[t];
                    step(&probe, g.track[4].keys[t], echo);
                }
                assert(!probe.won);
            }
        }
        no_solo(&m);
        printf("Stage %d: %d rounds, clear after %d ticks; no solo route\n", id, r, g.tick);
    }
    return 0;
}
