#include "sim.h"
#include "map.h"
#include "app.h"
#include "session.h"

#include <assert.h>
#include <stdio.h>

static const Map puzzle = {
    .tile = {
        "#######",
        "#@..#.#",
        "#.aA.!#",
        "#..b..#",
        "#######",
    },
    .w = 7, .h = 5, .limit = 8, .max = 3, .np = 2,
    .start = {1, 1}, .goal = {5, 2},
    .plate = {{2, 2}, {3, 3}}, .required = {1, 1}, .gate = {0, 0},
};

static void expect_pos(Pos p, int x, int y)
{
    assert(p.x == x && p.y == y);
}

static void test_collision(void)
{
    Game g = {.m = &puzzle};
    reset_loop(&g, 0);

    step(&g, 'w', NULL);
    expect_pos(g.actor[0], 1, 1);

    g.actor[0] = (Pos){2, 2};
    step(&g, 'd', NULL);
    expect_pos(g.actor[0], 2, 2);
    assert(!g.open[0]);

    /* 대각선 키는 행동이 아니므로 움직이지 않는다. */
    for (const char *k = "qezc"; *k; k++) {
        assert(!is_action(*k));
        step(&g, *k, NULL);
        expect_pos(g.actor[0], 2, 2);
    }
}

/* 시작 위치를 따로 적은 회차만 그곳에서, 나머지는 @에서 시작한다. */
static void test_round_start(void)
{
    Map map = puzzle;
    map.round_start[1] = (Pos){1, 3};
    Game g = {.m = &map};
    reset_loop(&g, 2);
    expect_pos(g.actor[0], 1, 1);
    expect_pos(g.actor[1], 1, 3);
    expect_pos(g.actor[2], 1, 1);

    /* 2회차의 플레이어와 3회차의 2번 Echo는 같은 곳에서 출발한다. */
    reset_loop(&g, 1);
    expect_pos(g.actor[1], 1, 3);
    step(&g, 'd', ".");
    expect_pos(g.actor[1], 2, 3);
}

/* 상자: K로 들고 놓는다. 들고 있으면 함께 움직이고, 놓인 상자는 발판을 누른다. */
static void test_box(void)
{
    Map map = puzzle;
    map.nb = 1;
    map.box[0] = (Pos){1, 2};
    Game g = {.m = &map};
    reset_loop(&g, 1);
    assert(g.box[0].x == 1 && g.box[0].y == 2 && !g.held[0]);

    /* 상자가 없는 칸에서 K는 아무 일도 없다. */
    step(&g, 'k', ".");
    assert(!g.held[0]);

    /* 2회차 플레이어가 상자 칸으로 가서 들고, 발판 a 위로 옮겨 놓는다. */
    step(&g, 's', ".");
    expect_pos(g.actor[1], 1, 2);
    step(&g, 'k', ".");
    assert(g.held[0] == 2);
    step(&g, 'd', ".");
    expect_pos(g.box[0], 2, 2);
    assert(g.charge[0]);
    step(&g, 'k', ".");
    assert(!g.held[0]);
    step(&g, 'a', ".");
    expect_pos(g.box[0], 2, 2);
    expect_pos(g.actor[1], 1, 2);
    assert(g.charge[0] && !g.open[0]);

    /* 상자와 Echo가 발판 두 개를 누르면 문이 열린다. */
    g.actor[0] = map.plate[1];
    step(&g, '.', ".");
    assert(g.open[0]);

    /* 다른 상자가 있는 칸에는 내려놓을 수 없다. */
    map.nb = 2;
    map.box[1] = (Pos){1, 3};
    reset_loop(&g, 0);
    g.actor[0] = (Pos){1, 3};
    step(&g, 'k', NULL);
    assert(g.held[1] == 1);
    g.box[0] = (Pos){1, 3};
    step(&g, 'k', NULL);
    assert(g.held[1] == 1);

    /* 회차가 바뀌면 상자는 처음 자리로, Echo의 K도 그대로 다시 실행된다. */
    map.nb = 1;
    reset_loop(&g, 1);
    expect_pos(g.box[0], 1, 2);
    g.actor[0] = (Pos){1, 2};
    step(&g, '.', "k");
    assert(g.held[0] == 1);
    step(&g, '.', "d");
    expect_pos(g.box[0], 2, 2);
}

static void test_gate(void)
{
    Game g = {.m = &puzzle};
    reset_loop(&g, 2);
    g.actor[0] = (Pos){1, 2};
    g.actor[1] = (Pos){2, 3};
    g.actor[2] = (Pos){4, 2};

    step(&g, 'a', "d.");
    assert(g.charge[0] && !g.charge[1] && !g.open[0]);

    step(&g, 'a', ".d");
    expect_pos(g.actor[2], 4, 2);
    assert(g.charge[0] && g.charge[1] && g.open[0]);

    step(&g, 'a', "a.");
    expect_pos(g.actor[2], 3, 2);
    assert(!g.charge[0] && g.open[0]);

    step(&g, 'd', "..");
    expect_pos(g.actor[2], 4, 2);
    assert(!g.open[0]);
}

static void test_finished_tick(void)
{
    Map map = puzzle;
    map.limit = 1;
    Game g = {.m = &map};
    reset_loop(&g, 0);
    step(&g, '.', NULL);
    step(&g, 'd', NULL);
    assert(g.tick == 1 && !g.won);
    assert(g.track[0].n == 0);
    expect_pos(g.actor[0], 1, 1);

    map.limit = 8;
    reset_loop(&g, 0);
    g.actor[0] = (Pos){4, 2};
    step(&g, 'd', NULL);
    step(&g, 'a', NULL);
    assert(g.tick == 1 && g.won);
    assert(g.track[0].n == 0);
    expect_pos(g.actor[0], 5, 2);
}

static void test_exit(void)
{
    Map map = puzzle;
    map.limit = 2;
    Game g = {.m = &map};
    reset_loop(&g, 1);
    g.actor[0] = g.actor[1] = (Pos){4, 2};
    g.track[0] = (Track){.n = 2, .keys = "aa"};

    step(&g, '.', "d");
    expect_pos(g.actor[0], 5, 2);
    assert(!g.won);

    step(&g, 'd', ".");
    expect_pos(g.actor[0], 5, 2);
    expect_pos(g.actor[1], 5, 2);
    assert(g.won && g.tick == map.limit);
}

static void test_replay(void)
{
    app.g = (Game){.m = &puzzle};
    app.screen = PLAY;
    reset_loop(&app.g, 0);
    app.g.actor[0] = (Pos){2, 2};
    app.pending = '.';
    session_tick();
    app.pending = 'd';
    session_tick();
    expect_pos(app.g.actor[0], 2, 2);
    assert(app.g.track[0].n == 2 && app.g.track[0].keys[1] == 'd');

    reset_loop(&app.g, 1);
    app.g.actor[0] = (Pos){2, 2};
    app.g.actor[1] = (Pos){2, 3};
    app.pending = 'd';
    session_tick();
    assert(app.g.open[0]);

    app.pending = '.';
    session_tick();
    expect_pos(app.g.actor[0], 3, 2);
}

static void test_first_stage(void)
{
    /* 문 점유: Echo가 발판에서 떠나도 문 칸에 누가 있으면 열린 상태 유지 */
    Map map;
    assert(read_map(&map, 1));
    Game g = {.m = &map};
    reset_loop(&g, 1);
    g.actor[0] = (Pos){21, 6};
    g.actor[1] = (Pos){5, 3};
    step(&g, 'd', "d");
    assert(g.open[0] && g.actor[0].x == 21);
    step(&g, 'a', "d");
    assert(g.actor[0].x == 22 && g.open[0]);
    step(&g, '.', "d");
    assert(!g.open[0]);

    /* 마지막 틱에 출구 도착은 클리어 */
    reset_loop(&g, 0);
    g.actor[0] = (Pos){26, 6};
    g.tick = 149;
    step(&g, 'd', NULL);
    assert(g.won && g.tick == 150);
}

static void test_power_cycle(void)
{
    Map m;
    assert(read_map(&m, 5));
    Game g = {.m = &m};
    reset_loop(&g, 1);
    g.actor[0] = m.generator;
    g.actor[1] = m.plate[0];
    for (int t = 0; t < 40; t++) {
        step(&g, '.', "k");
        assert(g.open[0] && g.power_until == 40 && g.ready_at == 60);
    }
    step(&g, 'w', "k");
    assert(!g.charge[0] && g.open[0]);
    while (g.tick < 60) {
        step(&g, '.', "k");
        assert(g.power_until == 40 && g.open[0]);
    }
    step(&g, '.', ".");
    assert(g.open[0] && g.power_until == 40);
    step(&g, '.', "k");
    assert(!g.open[0] && g.power_until == 101);
    reset_loop(&g, 0);
    assert(!g.power_until && !g.ready_at && !g.open[0]);

    reset_loop(&g, 3);
    g.actor[0] = m.generator;
    g.actor[1] = m.plate[2];
    g.actor[2] = m.plate[4];
    g.actor[3] = m.plate[5];
    g.tick = 60;
    g.power_until = 40;
    g.ready_at = 60;
    g.plate_since[2] = g.plate_since[4] = g.plate_since[5] = 1;
    step(&g, '.', "k..");
    assert(g.open[2]);
}

int main(void)
{
    test_power_cycle();
    test_first_stage();
    test_collision();
    test_round_start();
    test_box();
    test_gate();
    test_finished_tick();
    test_exit();
    test_replay();
    puts("PASS: collisions, plates, gates, exit and Echo replay");
    return 0;
}
