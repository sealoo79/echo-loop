#define _DARWIN_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#include "game.h"
#include "map.h"
#include "sim.h"
#include "store.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

/*
 * 프로토타입 검증을 그대로 옮긴 테스트.
 * BFS로 상하좌우 이동만 골라서 step()에 한 틱씩 넣어 목표 칸까지 걷는다.
 */
static void walk(Game *g, Pos target)
{
    const Map *m = g->m;
    Pos start = g->actor[g->round], queue[1080];
    int head = 0, tail = 1;
    int parent[1080];
    char action[1080], rev[1080];
    for (int i = 0; i < 1080; i++)
        parent[i] = -1;

    queue[0] = start;
    int first = start.y * m->w + start.x;
    parent[first] = first;
    int dest = target.y * m->w + target.x;
    const int dx[] = {1, -1, 0, 0}, dy[] = {0, 0, 1, -1};

    while (head < tail && parent[dest] < 0) {
        Pos p = queue[head++];
        for (int j = 0; j < 4; j++) {
            int x = p.x + dx[j], y = p.y + dy[j];
            if (x < 0 || x >= m->w || y < 0 || y >= m->h)
                continue;
            char c = m->tile[y][x];
            int k = y * m->w + x;
            if (parent[k] >= 0 || c == '#' || (c == 'A' && !g->open[0]))
                continue;
            parent[k] = p.y * m->w + p.x;
            action[k] = "dasw"[j];
            queue[tail++] = (Pos){x, y};
        }
    }
    assert(parent[dest] >= 0);

    int n = 0;
    for (int k = dest; k != first; k = parent[k])
        rev[n++] = action[k];
    while (n) {
        Action echo[ROUNDS - 1];
        for (int i = 0; i < g->round; i++)
            echo[i] = g->track[i].keys[g->tick];
        Action player = rev[--n];
        g->track[g->round].keys[g->tick] = player;
        step(g, player, echo);
    }
    g->track[g->round].n = g->tick;
    assert(g->actor[g->round].x == target.x && g->actor[g->round].y == target.y);
}

/* 정답 기록의 입력을 지금 회차에 한 틱씩 넣는다. */
static void type_keys(Game *g, const char *keys)
{
    for (int t = 0; keys[t] && keys[t] != '\n'; t++) {
        Action echo[ROUNDS - 1];
        for (int i = 0; i < g->round; i++)
            echo[i] = g->track[i].keys[g->tick];
        g->track[g->round].keys[g->tick] = keys[t];
        step(g, keys[t], echo);
    }
    g->track[g->round].n = g->tick;
}

int main(void)
{
    Map maps[5];
    for (int id = 1; id <= 5; id++)
        assert(read_map(&maps[id - 1], id));

    /* 3번(상자)과 4번(회차별 시작 위치)은 발판을 하나씩 밟는 방법으로 풀리지 않게 만든 맵이라
       정답 기록의 입력을 쓴다. */
    static char solution[LEVELS][ROUNDS][TICKS + 3];
    int solved[LEVELS] = {0};
    for (int id = 3; id <= 4; id++) {
        char path[64];
        snprintf(path, sizeof path, "maps/solutions/%d.txt", id);
        FILE *in = fopen(path, "r");
        assert(in);
        while (solved[id - 1] < ROUNDS &&
               fgets(solution[id - 1][solved[id - 1]], sizeof solution[0][0], in))
            solved[id - 1]++;
        assert(solved[id - 1] == maps[id - 1].max && fclose(in) == 0);
    }

    char tmp[] = "/tmp/echo-loop-test-XXXXXX";
    assert(mkdtemp(tmp) && chdir(tmp) == 0 && store_init());

    /* 스테이지마다: 회차마다 발판 하나씩 밟고 시간을 채움 → 마지막 회차에 출구 → 리플레이 확인 */
    for (int id = 1; id <= 5; id++) {
        Map *m = &maps[id - 1];
        int scripted = solved[id - 1] > 0;
        int echoes = scripted ? solved[id - 1] - 1 : m->np;
        Game g = {.m = m};
        for (int r = 0; r < echoes; r++) {
            reset_loop(&g, r);
            if (scripted)
                type_keys(&g, solution[id - 1][r]);
            else
                walk(&g, m->plate[r]);
            while (g.tick < m->limit) {
                Action echo[ROUNDS - 1];
                for (int i = 0; i < r; i++)
                    echo[i] = g.track[i].keys[g.tick];
                g.track[r].keys[g.tick] = '.';
                step(&g, '.', echo);
            }
            g.track[r].n = g.tick;
            assert(put_track(&g, r));
        }

        Game resumed = {.m = m};
        for (int r = 0; r < echoes; r++)
            assert(get_track(&resumed, r) == 1);
        reset_loop(&resumed, echoes);
        while (!scripted && !resumed.open[0] && resumed.tick < m->limit) {
            Action echo[ROUNDS - 1];
            for (int i = 0; i < resumed.round; i++)
                echo[i] = resumed.track[i].keys[resumed.tick];
            resumed.track[resumed.round].keys[resumed.tick] = '.';
            step(&resumed, '.', echo);
        }
        if (scripted) {
            type_keys(&resumed, solution[id - 1][echoes]);
        } else {
            assert(resumed.open[0]);
            walk(&resumed, m->goal);
        }
        assert(resumed.won && put_replay(&resumed));

        Game copy = {.m = m};
        Track last;
        assert(get_replay(&copy, &last) == 1);
        for (int t = 0; t < last.n; t++) {
            Action echo[ROUNDS - 1];
            for (int i = 0; i < copy.round; i++)
                echo[i] = copy.track[i].keys[t];
            step(&copy, last.keys[t], echo);
        }
        assert(copy.won && copy.tick == last.n);
        printf("Stage %d: clear and replay at tick %d\n", id, copy.tick - 1);
    }

    puts("PASS: five stages resumed and replayed");
    return 0;
}
